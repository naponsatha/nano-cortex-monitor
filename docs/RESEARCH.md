# Nano Cortex — protocol research

Log of what we learn capturing a real Neural DSP Nano Cortex.

## PROJECT SHELVED (2026-07-10)

A live rig/effect/tuner mirror like kpp-monitor is **not buildable** on this
hardware. The Nano Cortex transmits no device state over MIDI (confirmed by
capture + official docs), MIDI out is USB-C only, and the LilyGO is itself a USB
*device* — so a standalone board can't even read the one thing that IS sent
(preset-load PC) without a USB host in the middle. And even with a host you get
only a preset *number*, never the name (the device never sends names).

Since the goal was "see the current preset name on a standalone LilyGO," and that
is physically impossible here, the project is shelved. Revisit only if a future
NanOS adds state reporting. Full reasoning below.

## VERDICT (2026-07-10): the Kemper approach does NOT transfer

The Nano Cortex does **not** broadcast its state over MIDI. Confirmed both by
capture (silent on preset change / effect toggle / tuner) and by Neural DSP's
official MIDI docs. This breaks the core assumption the project inherited from
kpp-monitor. See "What this means" below before writing any display firmware.

## Open questions — resolved

- [x] USB role / power: **USB device**, not host. It enumerates as a 4-in/3-out
      24-bit/48kHz USB2 **audio + MIDI interface** for a computer/phone. It does
      NOT act as a USB host that powers + feeds the ESP32 (the Kemper's USB-A
      port did). So the kpp-monitor topology (ESP32 plugged into the modeler,
      powered + fed by it) does not apply — see topology note below.
- [x] Exposes USB-MIDI? **YES**, class-compliant. rtmidi sees one port
      `Nano Cortex` (macOS, direct USB).
- [x] Manufacturer/header bytes for SysEx: **N/A** — no device-state SysEx is
      emitted at all.
- [x] Preset change → what message? **Nothing automatic.** The device only sends
      MIDI the user has manually assigned. You *can* configure a preset to send a
      PC (or up to 12 CC/PC messages) "on preset load", and footswitches I/II can
      send up to 12 messages each. If (and only if) the user sets that up, we can
      observe which preset loaded. Preset slots map to PC 0–63 by convention.
- [x] Preset NAME: **not sent over MIDI.** No way to read it.
- [x] Effect blocks on/off + type: **not sent over MIDI.** No way to read it.
      (The device *receives* CC#35 = CAPTURE slot bypass, and CC#1 = expression
      pedal, but does not report block state back out.)
- [x] Tuner note/deviation: **not sent over MIDI.** No way to read it.
- [x] Streams on its own / needs handshake? **Neither.** There is no state
      stream and no handshake that unlocks one. Silence is by design.
- [ ] Open-source controller project to crib from: none found for *reading* state
      (there is none to read). Morningstar/other MIDI controllers only *send* PC/CC
      *to* the Nano Cortex.

## What this means for the project

The original goal — a live rig/effect/tuner mirror like kpp-monitor — is **not
achievable by listening to MIDI**, because the Nano Cortex transmits no state.

What IS possible over MIDI:
- **Preset-load PC monitor.** If the user assigns each preset to send a PC on
  load, the ESP32 can catch that PC and show "PRESET N" (number only — no name,
  no effect detail). Low value, high setup burden on the user.
- **Footswitch-echo.** Show which footswitch-assigned messages fired. Also low
  value.

Directions that could revive a useful display (need a decision — see chat):
1. **Drop the read-from-device idea.** Reframe as a MIDI *controller/foot* display
   or a generic USB-MIDI monitor, not a mirror.
2. **Audio-side tuner.** The device is also a USB *audio* interface (4-in). A
   host could run a pitch detector on the guitar input and drive a tuner display.
   That's a computer/Pi in the chain, not a standalone ESP32 — different project.
3. **Shelve** until/unless Neural DSP adds a state-reporting protocol in a future
   NanOS. Watch the changelog.

## Topology note

Kemper: ESP32 = USB-MIDI *device* plugged into the Kemper's USB-A *host* port;
Kemper powers + feeds it. Nano Cortex: it is itself a USB *device* (needs a host
like a computer). Two USB devices can't talk directly — so even the physical
"plug the LilyGO into the modeler" shape from kpp-monitor does not work here.

## Capture setup (for reference)

Nano Cortex → computer (USB). Python + `python-rtmidi`:

```bash
~/.pio-venv/bin/python tools/nano_capture.py --log docs/capture-session1.log
```

Session 1 (2026-07-10): opened port, changed presets, toggled effects, opened
tuner + plucked strings on the device → **zero inbound messages** the whole time.
Consistent with the docs: nothing is transmitted unless the user assigns it.
