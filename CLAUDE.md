# CLAUDE.md — Nano Cortex Monitor

USB display for the **Neural DSP Nano Cortex**, on a **LilyGO T-Display-S3**.
Same idea as the sister project `../kpp-monitor` (which does this for a Kemper
Profiler Player): plug an ESP32-S3 display into the amp modeler over USB, read
its state over MIDI, and show rig/effect/tuner on the LCD.

**Status: research phase.** The Nano Cortex USB topology and MIDI protocol are
not yet known — they must be captured from a real device first (see below).

## Build & flash (planned)

```bash
# PlatformIO in a venv (not on PATH globally on this machine):
~/.pio-venv/bin/pio run -e lilygo-t-display-s3            # compile
~/.pio-venv/bin/pio run -e lilygo-t-display-s3 -t upload  # flash (board on USB direct)
```

Flashing needs the LilyGO on the computer directly (single USB-C = serial +
USB-MIDI). You cannot flash through the modeler.

## First: figure out the unknowns (research phase)

Before any firmware, answer these by testing a real Nano Cortex:

1. **USB role / power.** Does the Nano Cortex act as a USB **host** (powers the
   ESP32 and feeds it class-compliant MIDI, like the Kemper's USB-A port)? Or is
   it a USB **device** only (then it needs a separate host — computer/Pi — and
   the whole topology changes)? This decides whether the project is even the same
   shape as kpp-monitor.
2. **MIDI transport.** Does it expose USB-MIDI at all? Neural DSP's protocol is
   its own — NOT Kemper SysEx. Expect different manufacturer ID, different
   addresses, possibly a proprietary/bidirectional scheme like the Kemper's.
3. **What it reports.** Rig/preset name, effect blocks + on/off, tuner, tempo —
   capture which of these the device actually sends and how.

### How to capture (reuse the kpp-monitor method)

Connect **Nano Cortex → computer** and run a Python rtmidi probe (see
`../kpp-monitor/tools/kemper_capture.py` for the pattern — adapt, don't copy the
Kemper bytes). Watch what arrives; change presets / toggle effects / open the
tuner on the device and see which messages move. Log raw bytes. Identify:
- manufacturer/header bytes
- preset-change signal (Program Change? SysEx? bidirectional sense dump?)
- per-effect state address(es)
- tuner engage flag + note/deviation

If the device only streams when prompted (like the Kemper's bidirectional
beacon), you'll need to find/replicate that handshake first — check for an
open-source controller project for the Nano Cortex (the Kemper work leaned on
PySwitch).

## Hard-won lessons from kpp-monitor — DO NOT relearn these

The Kemper build spent a long time chasing a "display freezes after a while"
bug that turned out to be **five stacked causes**. If the Nano Cortex build uses
the same LilyGO T-Display-S3 + TinyUSB-MIDI + LovyanGFX stack, these WILL bite
again. Bake the fixes in from the start:

1. **No `delay()` in `loop()`.** The USB-MIDI RX FIFO is tiny; the loop must spin
   fast to keep it drained. A `delay(1)` slowed the loop ~400× and overflowed it.
2. **Enlarge the RX FIFO.** Stock Arduino-ESP32 USB-MIDI RX FIFO is **64 bytes**
   and overflows on bursts. A plain `-D CFG_TUD_MIDI_RX_BUFSIZE` does NOT take
   (the framework header `#define`s it from sdkconfig). Use a custom config:
   `src/kpp_tusb_config.h`-style file via `-D CFG_TUSB_CONFIG_FILE=\"...\"` +
   `-I src`, predefining `CONFIG_TINYUSB_MIDI_RX_BUFSIZE` = 512. Confirm with a
   `static_assert`.
3. **Drain RX fully every loop** (`while MIDI.read()`, capped ~512), and gate all
   MIDI I/O on `TinyUSBDevice.mounted()` (re-arm on remount).
4. **ST7789 data-bus keep-alive.** The parallel bus stalls when idle and the next
   `pushSprite` hangs (~30 min sitting still). A ~1 Hz heartbeat that forces a
   full redraw keeps it warm — and doubles as a visible alive-dot.
5. **MIDI parser desync watchdog.** After long idle the FortySevenEffects parser
   can wedge mid-frame (raw bytes arrive, complete frames stop). Count complete
   frames; if they stall for ~4 s while live, reset the parser (`MIDI.begin`).

Also useful: an on-screen debug counter (raw reads / frames / parsed) is how the
freeze causes were isolated — build one early.

Full write-up: `../kpp-monitor/docs/PROJECT_OVERVIEW.md` → "The freeze saga".

## Board

LilyGO T-Display-S3 (ESP32-S3, 1.9" ST7789 170×320, USB-C). `ARDUINO_USB_MODE=0`
(TinyUSB OTG device mode) is mandatory for USB-MIDI. Target the exact
T-Display-S3 (not Long/Pro/AMOLED/old-ESP32 — different panels/pins).

## Layout goal

Follow the sister project's Version B: a compact per-slot signal-chain view.
Nano Cortex has fewer blocks than the Kemper — decide the tile set once the
protocol capture shows what blocks it exposes.
