// PageMind web installer: Web Serial + esptool-js.
// Installs into the inactive OTA slot, then points otadata at it, the same way an
// over-the-air update does. If anything fails before the boot switch, the reader
// keeps starting the firmware it had.
import { ESPLoader, Transport, ESPRESSIF_VID } from "./vendor/esptool-js/bundle.js";
import {
  PARTITION_TABLE_ADDR, PARTITION_TABLE_SIZE, OTADATA_SECTOR,
  parsePartitionTable, otaLayout, isX4ProLayout, planOta, buildOtaSector,
  checkImage, sha256Hex, md5Hex,
} from "./flash-core.js";

const $ = (s) => document.querySelector(s);
const canFlash = "serial" in navigator;
const NAMES = { pagemind: "PageMind", crosspoint: "official CrossPoint" };
const X4PRO_FLASH = 16 * 1024 * 1024;

let manifest = null;
const manifestReady = fetch("firmware/latest.json", { cache: "no-store" })
  .then((r) => (r.ok ? r.json() : null))
  .then((m) => {
    manifest = m;
    if (m?.pagemind?.version) $("#fw-version").textContent = `PageMind ${m.pagemind.version}`;
    return m;
  })
  .catch(() => null);

// ---------- dialog ----------
const dlg = $("#flasher");
const ui = {
  title: $("#fl-title"), steps: [...dlg.querySelectorAll("[data-step]")], bar: $("#fl-bar"), pct: $("#fl-pct"),
  warn: $("#fl-warn"), warnText: $("#fl-warn-text"), done: $("#fl-done"), doneText: $("#fl-done-text"),
  error: $("#fl-error"), errorText: $("#fl-error-text"), log: $("#fl-log"), keep: $("#fl-keep"),
  close: $("#fl-close"), retry: $("#fl-retry"),
};
let busy = false;

function log(line) { ui.log.textContent += line + "\n"; ui.log.scrollTop = ui.log.scrollHeight; }
function step(name, state) {
  for (const li of ui.steps) if (li.dataset.step === name) li.dataset.state = state;
}
function progress(frac, label) {
  ui.bar.style.width = `${Math.round(frac * 100)}%`;
  ui.pct.textContent = label ?? `${Math.round(frac * 100)}%`;
}
function reset(kind) {
  ui.title.textContent = `Installing ${NAMES[kind]}`;
  ui.steps.forEach((li) => (li.dataset.state = "todo"));
  [ui.warn, ui.done, ui.error].forEach((el) => (el.hidden = true));
  ui.keep.hidden = false;
  ui.log.textContent = "";
  progress(0, "");
}
// Asks the person whether to continue; resolves true or false.
function confirmWarning(html) {
  ui.warnText.innerHTML = html;
  ui.warn.hidden = false;
  return new Promise((resolve) => {
    const go = $("#fl-warn-go"), stop = $("#fl-warn-stop");
    const done = (v) => { ui.warn.hidden = true; go.onclick = stop.onclick = null; resolve(v); };
    go.onclick = () => done(true);
    stop.onclick = () => done(false);
  });
}

class Stop extends Error {}

async function download(entry) {
  const res = await fetch(`firmware/${entry.file}`, { cache: "no-store" });
  if (!res.ok) throw new Error(`Could not download the firmware (HTTP ${res.status}).`);
  const total = Number(res.headers.get("content-length")) || entry.size || 0;
  const reader = res.body.getReader();
  const chunks = [];
  let got = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    chunks.push(value);
    got += value.length;
    if (total) progress(got / total, `Downloading… ${(got / 1048576).toFixed(1)} MB`);
  }
  const image = new Uint8Array(got);
  let o = 0;
  for (const c of chunks) { image.set(c, o); o += c.length; }
  const sha = await sha256Hex(image);
  if (entry.sha256 && sha !== entry.sha256) throw new Error("The downloaded firmware failed its checksum. Please try again.");
  log(`Downloaded ${entry.file}, ${image.length} bytes, sha256 ${sha}`);
  return image;
}

async function install(kind) {
  if (busy) return;
  busy = true;
  reset(kind);
  dlg.showModal();
  let transport = null, phase = "start";
  const guard = (e) => { if (phase === "write" || phase === "boot") { e.preventDefault(); e.returnValue = ""; } };
  addEventListener("beforeunload", guard);
  try {
    // 1. Firmware first, so a bad download never touches the reader.
    step("download", "run");
    const m = manifest ?? (await manifestReady);
    const entry = m?.[kind];
    if (!entry) throw new Error("The firmware list is not available right now. Please try again later.");
    const image = await download(entry);
    step("download", "ok");

    // 2. Connect
    step("connect", "run");
    progress(0, "Choose your reader in the browser window");
    let port;
    try {
      port = await navigator.serial.requestPort({ filters: [{ usbVendorId: ESPRESSIF_VID }] });
    } catch {
      throw new Stop("No reader selected. Plug it in with a data cable, wake it, and try again.");
    }
    transport = new Transport(port, false);
    const terminal = { clean() {}, writeLine: (s) => log(s), write: (s) => log(s) };
    const loader = new ESPLoader({ transport, baudrate: 115200, terminal });
    phase = "connect";
    let chipDesc;
    try {
      chipDesc = await loader.main();
    } catch (e) {
      log(`Connect failed: ${e?.stack || e}`);
      const busy = /open|busy|access|NetworkError|InvalidState/i.test(`${e?.name} ${e?.message}`);
      throw new Stop(busy
        ? "The reader is in use by another app or browser tab. Close it (for example another flasher tab or Arduino), then try again. Nothing was changed."
        : "The reader didn't answer. Unplug it, plug it back in, wake it, and try again. Some readers bought from third-party stores have USB flashing locked. Nothing was changed.");
    }
    log(`Connected: ${chipDesc}`);
    step("connect", "ok");

    // 3. Check the reader
    step("check", "run");
    const chip = loader.chip;
    if (chip.CHIP_NAME !== "ESP32-S3") {
      throw new Stop(`This reader has an ${chip.CHIP_NAME} chip. This firmware is built for the Xteink X4 Pro (ESP32-S3) and cannot run on it, so nothing was changed.`);
    }
    const flashId = await loader.readFlashId();
    const flashBytes = 1 << ((flashId >> 16) & 0xFF);
    log(`Flash: ${flashBytes / 1048576} MB (id 0x${flashId.toString(16)})`);
    const table = await loader.readFlash(PARTITION_TABLE_ADDR, PARTITION_TABLE_SIZE);
    const parts = parsePartitionTable(table);
    parts.forEach((p) => log(`  ${p.label.padEnd(10)} type ${p.type} sub 0x${p.subtype.toString(16)} at 0x${p.offset.toString(16)} size 0x${p.size.toString(16)}`));
    const layout = otaLayout(parts);
    if (!layout) throw new Stop("This reader's memory layout has no room for safe updates, so nothing was changed.");
    if (!isX4ProLayout(layout) || flashBytes !== X4PRO_FLASH) {
      const go = await confirmWarning(`This doesn't look like an <strong>Xteink X4 Pro</strong>. ${NAMES[kind]} is built for the X4 Pro and may not work on this reader. If it doesn't start, use <em>Restore official CrossPoint</em> or your reader's own recovery tool.`);
      if (!go) throw new Stop("Cancelled. Nothing was changed.");
    }
    const otadata = await loader.readFlash(layout.otadata.offset, 2 * OTADATA_SECTOR);
    const plan = planOta(otadata);
    const slot = layout.apps[plan.targetSlot];
    log(`Booting slot ${plan.activeSlot}; installing into slot ${plan.targetSlot} at 0x${slot.offset.toString(16)}; next seq ${plan.newSeq}`);
    const bad = checkImage(image, chip.IMAGE_CHIP_ID, slot.size);
    if (bad) throw new Stop(`${bad} Nothing was changed.`);
    step("check", "ok");

    // 4. Write the firmware into the slot that is not running
    step("write", "run");
    phase = "write";
    await loader.writeFlash({
      fileArray: [{ data: image, address: slot.offset }],
      flashMode: "keep", flashFreq: "keep", flashSize: "keep", eraseAll: false, compress: true,
      reportProgress: (_i, written, total) => progress(written / total, `Installing… ${Math.round((written / total) * 100)}%`),
      calculateMD5Hash: md5Hex,
    });
    step("write", "ok");

    // 5. Point the bootloader at the new slot
    step("boot", "run");
    phase = "boot";
    progress(1, "Switching to the new version…");
    await loader.writeFlash({
      fileArray: [{ data: buildOtaSector(plan.newSeq), address: layout.otadata.offset + plan.writeSector * OTADATA_SECTOR }],
      flashMode: "keep", flashFreq: "keep", flashSize: "keep", eraseAll: false, compress: false,
      calculateMD5Hash: md5Hex,
    });
    const check = planOta(await loader.readFlash(layout.otadata.offset, 2 * OTADATA_SECTOR));
    if (check.activeSlot !== plan.targetSlot) throw new Error("The reader did not accept the switch to the new version.");
    phase = "restart";
    step("boot", "ok");

    // 6. Release the reader. The X4 Pro does not reliably restart over USB, so the
    // person replugs and holds the power button (same advice as CrossPoint's flasher).
    step("restart", "run");
    try {
      await transport.setDTR(false);
      await transport.setRTS(true);
      await new Promise((r) => setTimeout(r, 100));
      await loader.after("hard_reset");
    } catch (e) {
      log(`Reset skipped: ${e?.message || e}`);
    }
    await transport.disconnect().catch(() => {});
    transport = null;
    step("restart", "ok");
    phase = "done";

    ui.keep.hidden = true;
    const restart = "<strong>Unplug the USB cable, plug it back in, then press and hold the power button</strong> until the reader starts.";
    ui.doneText.innerHTML = kind === "pagemind"
      ? `PageMind ${entry.version} is installed. ${restart} Your books are still there. Next, <a class="link" href="#install-ai" data-close>turn on Ask AI</a>.`
      : `Official CrossPoint ${entry.version} is installed. ${restart} Your books are still there.`;
    ui.done.hidden = false;
  } catch (err) {
    const running = ui.steps.find((li) => li.dataset.state === "run");
    if (running) running.dataset.state = "fail";
    ui.pct.textContent = "";
    log(`Error: ${err?.stack || err}`);
    const kept = phase === "boot"
      ? "The new firmware may be half switched. Run the installer again before unplugging."
      : phase === "write" || phase === "connect" || phase === "start"
        ? "Your reader still starts the version it had before."
        : "";
    ui.errorText.textContent = `${err instanceof Stop ? err.message : `Something went wrong: ${err?.message || err}`} ${err instanceof Stop ? "" : kept}`.trim();
    ui.keep.hidden = true;
    ui.error.hidden = false;
  } finally {
    if (transport) await transport.disconnect().catch(() => {});
    removeEventListener("beforeunload", guard);
    busy = false;
    ui.retry.onclick = () => install(kind);
  }
}

// ---------- wiring ----------
function say(msg) {
  const t = $("#toast");
  t.textContent = msg;
  t.classList.add("is-on");
  clearTimeout(say.t);
  say.t = setTimeout(() => t.classList.remove("is-on"), 4200);
}
if (!canFlash) $("#browser-note").hidden = false;

for (const [sel, kind] of [["#install-btn", "pagemind"], ["#restore-btn", "crosspoint"]]) {
  $(sel).addEventListener("click", (e) => {
    e.preventDefault();
    if (!canFlash) { say("Open this page in Chrome or Edge on a computer to install."); return; }
    install(kind);
  });
}
ui.close.addEventListener("click", () => { if (!busy) dlg.close(); });
dlg.addEventListener("cancel", (e) => { if (busy) e.preventDefault(); });
dlg.addEventListener("click", (e) => { if (e.target.closest("[data-close]")) dlg.close(); });
