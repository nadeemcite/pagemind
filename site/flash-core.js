// Pure helpers for the web installer: partition table, otadata, image checks.
// No browser or device access here, so these can be tested in Node.

export const PARTITION_TABLE_ADDR = 0x8000;
export const PARTITION_TABLE_SIZE = 0xC00;
export const OTADATA_SECTOR = 0x1000;
export const OTA_ENTRY_SIZE = 32;

// The X4 Pro layout PageMind is built for (partitions.csv).
export const X4PRO_LAYOUT = { otadata: [0xE000, 0x2000], app0: [0x10000, 0x640000], app1: [0x650000, 0x640000] };

// ESP-IDF esp_ota_img_states_t
const OTA_STATE_INVALID = 3;
const OTA_STATE_ABORTED = 4;
const OTA_STATE_UNDEFINED = 0xFFFFFFFF;

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();

// Same as Python binascii.crc32(data, start).
export function crc32(bytes, start = 0) {
  let c = (start ^ 0xFFFFFFFF) >>> 0;
  for (const b of bytes) c = CRC_TABLE[(c ^ b) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

// ESP-IDF bootloader_common_ota_select_crc: CRC of the 4 seq bytes.
export function otaSeqCrc(seq) {
  const b = new Uint8Array(4);
  new DataView(b.buffer).setUint32(0, seq >>> 0, true);
  return crc32(b, 0xFFFFFFFF);
}

export function parsePartitionTable(bytes) {
  const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const parts = [];
  for (let o = 0; o + 32 <= bytes.length; o += 32) {
    const magic = dv.getUint16(o, true);
    if (magic === 0xEBEB || magic === 0xFFFF) break; // MD5 row or end
    if (magic !== 0x50AA) throw new Error(`Bad partition table entry at 0x${o.toString(16)}.`);
    let label = "";
    for (let i = 12; i < 28 && bytes[o + i]; i++) label += String.fromCharCode(bytes[o + i]);
    parts.push({ type: bytes[o + 2], subtype: bytes[o + 3], offset: dv.getUint32(o + 4, true), size: dv.getUint32(o + 8, true), label });
  }
  return parts;
}

// Finds otadata and the two OTA app slots. Returns null when the layout cannot be used.
export function otaLayout(parts) {
  const otadata = parts.find((p) => p.type === 1 && p.subtype === 0);
  const app0 = parts.find((p) => p.type === 0 && p.subtype === 0x10);
  const app1 = parts.find((p) => p.type === 0 && p.subtype === 0x11);
  if (!otadata || !app0 || !app1 || otadata.size < 2 * OTADATA_SECTOR) return null;
  return { otadata, apps: [app0, app1] };
}

export function isX4ProLayout(layout) {
  if (!layout) return false;
  const eq = (p, [off, size]) => p.offset === off && p.size === size;
  return eq(layout.otadata, X4PRO_LAYOUT.otadata) && eq(layout.apps[0], X4PRO_LAYOUT.app0) && eq(layout.apps[1], X4PRO_LAYOUT.app1);
}

function readEntry(bytes, at) {
  const dv = new DataView(bytes.buffer, bytes.byteOffset + at, OTA_ENTRY_SIZE);
  const seq = dv.getUint32(0, true);
  const state = dv.getUint32(24, true);
  const crc = dv.getUint32(28, true);
  const valid = seq !== 0xFFFFFFFF && crc === otaSeqCrc(seq) && state !== OTA_STATE_INVALID && state !== OTA_STATE_ABORTED;
  return { seq, state, crc, valid };
}

// Works out which slot boots now and what to write so the other slot boots next.
// Mirrors the ESP-IDF bootloader: the highest valid seq wins, slot = (seq - 1) % 2.
export function planOta(otadataBytes) {
  const entries = [readEntry(otadataBytes, 0), readEntry(otadataBytes, OTADATA_SECTOR)];
  const valid = entries.map((e, i) => ({ ...e, sector: i })).filter((e) => e.valid);
  let activeSlot = 0, maxSeq = 0, activeSector = -1;
  if (valid.length) {
    const top = valid.reduce((a, b) => (b.seq > a.seq ? b : a));
    maxSeq = top.seq;
    activeSlot = (top.seq - 1) % 2;
    activeSector = top.sector;
  }
  const targetSlot = 1 - activeSlot;
  let newSeq = maxSeq + 1;
  if ((newSeq - 1) % 2 !== targetSlot) newSeq++;
  const writeSector = activeSector === 0 ? 1 : 0;
  return { entries, activeSlot, targetSlot, newSeq, writeSector };
}

// One full otadata sector holding a single entry that boots `seq`.
export function buildOtaSector(seq) {
  const sector = new Uint8Array(OTADATA_SECTOR).fill(0xFF);
  const dv = new DataView(sector.buffer);
  dv.setUint32(0, seq >>> 0, true);
  // bytes 4..23: seq_label, left erased
  dv.setUint32(24, OTA_STATE_UNDEFINED, true); // boot normally, no pending verify
  dv.setUint32(28, otaSeqCrc(seq), true);
  return sector;
}

// Checks a firmware file is an app image for the connected chip and fits the slot.
export function checkImage(image, imageChipId, slotSize) {
  if (image.length < 24 || image[0] !== 0xE9) return "This file is not an ESP32 firmware image.";
  const chipId = image[12] | (image[13] << 8);
  if (imageChipId !== undefined && chipId !== imageChipId) return "This firmware is built for a different chip.";
  if (image.length > slotSize) return "This firmware is larger than the reader's app slot.";
  return null;
}

export async function sha256Hex(bytes) {
  const d = await crypto.subtle.digest("SHA-256", bytes);
  return [...new Uint8Array(d)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

// MD5 (RFC 1321), used only to let esptool-js verify what landed in flash.
export function md5Hex(bytes) {
  const K = new Uint32Array(64), S = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
  for (let i = 0; i < 64; i++) K[i] = Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) >>> 0;
  const len = bytes.length, padLen = ((len + 8) >>> 6) + 1 << 6;
  const buf = new Uint8Array(padLen);
  buf.set(bytes); buf[len] = 0x80;
  const dv = new DataView(buf.buffer);
  dv.setUint32(padLen - 8, (len * 8) >>> 0, true);
  dv.setUint32(padLen - 4, Math.floor(len / 0x20000000), true);
  let a0 = 0x67452301, b0 = 0xEFCDAB89, c0 = 0x98BADCFE, d0 = 0x10325476;
  const M = new Uint32Array(16);
  for (let off = 0; off < padLen; off += 64) {
    for (let i = 0; i < 16; i++) M[i] = dv.getUint32(off + i * 4, true);
    let A = a0, B = b0, C = c0, D = d0;
    for (let i = 0; i < 64; i++) {
      let F, g;
      if (i < 16) { F = (B & C) | (~B & D); g = i; }
      else if (i < 32) { F = (D & B) | (~D & C); g = (5 * i + 1) % 16; }
      else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) % 16; }
      else { F = C ^ (B | ~D); g = (7 * i) % 16; }
      const s = S[(i >> 4) * 4 + (i % 4)];
      const x = (A + F + K[i] + M[g]) >>> 0;
      A = D; D = C; C = B;
      B = (B + ((x << s) | (x >>> (32 - s)))) >>> 0;
    }
    a0 = (a0 + A) >>> 0; b0 = (b0 + B) >>> 0; c0 = (c0 + C) >>> 0; d0 = (d0 + D) >>> 0;
  }
  const out = new Uint8Array(16), odv = new DataView(out.buffer);
  [a0, b0, c0, d0].forEach((v, i) => odv.setUint32(i * 4, v, true));
  return [...out].map((b) => b.toString(16).padStart(2, "0")).join("");
}
