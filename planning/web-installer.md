# PageMind web installer and landing page

**Status:** Deployed on Nadeem's go (2026-12-10) for a demo, before the device test.
The install button is labelled Beta. Gate 2 (two device installs) is still owed.
Phase 1 approved and pushed (`aedbfdd9`). Phase 2 built, browser-tested
up to port selection; waiting on the two device installs (gate 2).

Phase 2 files: `site/installer.js` (flow and dialog), `site/flash-core.js`
(partition table, otadata, image checks; unit-tested in Node), vendored
`site/vendor/esptool-js/` 0.7.1, `site/fetch-firmware.sh` (copies the latest
PageMind and CrossPoint X4 Pro `.bin` into `site/firmware/`, gitignored).
Ask AI settings live on the SD card (`/.crosspoint/ai.json`), so a reinstall
keeps them.

## Decisions (Nadeem, 2026-12-10)

- Hosting: GitHub Pages.
- Look: ink on paper (warm paper, ink, Literata serif, amber accent).
- Restore official CrossPoint: yes, a button on the installer.
- Other devices: warn but allow. A different chip (X4/X3 are ESP32-C3) cannot
  run the X4 Pro build at all, so a wrong chip is still a hard stop; other
  ESP32-S3 devices get a warning and may continue.
- AI setup: a short 3-step guide on the page, linking to the README.

## Goal

A GitHub Pages site for PageMind that works as an advert and an installer.
A visitor sees what PageMind does, clicks **Install PageMind**, plugs in the
reader by USB-C, and the page installs the latest release from the browser.
The page says PageMind runs best on the **Xteink X4 Pro**. The README links to
the site at the top.

## Facts this plan rests on

- CrossPoint's flasher (`crosspointreader.com/install`) is a static page using
  Web Serial and `esptool-js`. It reads the partition table and `otadata`,
  writes the new firmware into the **inactive** app slot, then updates
  `otadata` to boot it. It filters on USB vendor `0x303A` (Espressif).
- Our partition table (`partitions.csv`): `otadata` at `0xE000`, `app0` at
  `0x10000`, `app1` at `0x650000`, each `0x640000`.
- GitHub release downloads send no `Access-Control-Allow-Origin` header
  (checked 2026-12-10), so a web page cannot fetch the `.bin` from the
  release. The site must serve its own copy, published by CI.
- Web Serial works only in desktop Chrome, Edge and Opera. Not in Safari,
  Firefox, or on phones.
- The README fallback `esptool ... write_flash 0x10000` is wrong for a
  reader that last updated over the air (it boots `app1`). Fix in Phase 3.
- Licences: CrossPoint is MIT. `esptool-js` is Apache-2.0. We write our own
  `otadata` code from the ESP-IDF format, not copied from CrossPoint's site.

## Phase 1: Landing page design (no flashing)

**Work**
- A static site in `site/` (plain HTML, CSS and a little JS; no framework
  build step), using the existing images in `docs/images/pagemind/` and the
  demo video in `demo/out/`.
- Sections: hero with the reader and the main CTA; what it does (Ask AI:
  explain, translate, summarize so far; reading stats and streaks; many
  languages); how it works (reader → your own server → the AI you choose);
  privacy (your server, your key; nothing goes to the project); "Best on
  Xteink X4 Pro"; install section (placeholder in this phase); open-source
  footer with GitHub and CrossPoint credit.
- Works on phones for reading. On phones and non-Chromium browsers the
  install button explains it needs desktop Chrome or Edge.

**Exit gate:** Nadeem reviews screenshots (desktop and phone) and the local
preview, and approves the look and copy.

## Phase 2: The installer

**Work**
- `esptool-js` over Web Serial, pinned version, vendored into `site/`.
- Flow: connect → check chip is ESP32-S3 with 16 MB flash and our partition
  layout → read `otadata` → write firmware into the inactive slot → read it
  back and check SHA-256 → update `otadata` → reboot. Any failed check stops
  before writing anything.
- Firmware comes from the site itself (`/firmware/latest.json` with version,
  file name, size and SHA-256).
- Optional (see questions): **Restore CrossPoint** button.
- Clear steps for "the reader is not found" (wake it, use a data cable,
  hold the button while plugging in) and a link to
  `docs/fix-bricked-xteink.md`.

**Exit gate:** Nadeem installs from a local preview on his X4 Pro twice,
once with the reader booting from each slot, and the reader keeps books and
progress both times.

## Phase 3: Publish

**Work**
- Workflow `.github/workflows/pages.yml`: on each release (and on manual
  run), copy the latest release `.bin` into the site, write `latest.json`,
  and deploy to GitHub Pages at `https://nadeemcite.github.io/pagemind/`.
- Turn on GitHub Pages (source: GitHub Actions).
- README: link to the site at the very top; install step 1 points to the
  site first; fix the `esptool` fallback (clear `otadata` first).
- Check the live site in Chrome, run one install from the live URL.

**Exit gate:** live URL works, Nadeem approves the push. Commits and pushes
happen only on Nadeem's explicit go (repository rule).
