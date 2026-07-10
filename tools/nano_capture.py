#!/usr/bin/env python3
"""
Nano Cortex MIDI capture / discovery tool  (cross-platform: Windows, macOS, Linux)

RESEARCH PHASE. Unlike the Kemper, we do NOT yet know the Nano Cortex protocol:
its manufacturer/header bytes, whether it needs a handshake to stream, or what it
reports. So this tool is deliberately dumb and passive by default: it opens the
port and prints EVERYTHING that arrives, with SysEx decoded generically. Change
presets / toggle effects / open the tuner on the device and watch which bytes move.

SETUP (macOS/Linux):
    ~/.pio-venv/bin/pip install python-rtmidi
    ~/.pio-venv/bin/python tools/nano_capture.py

SETUP (Windows):
    py -m pip install python-rtmidi
    py tools\\nano_capture.py

Flags:
    --port "<substr>"  pick input port by name substring (default: auto-guess)
    --list             list ports and exit
    --raw              print every message raw, no dedup/summary
    --log FILE         also append raw hex lines to FILE

Neural DSP's USB MIDI manufacturer ID is not the Kemper's. If nothing arrives,
the device may be USB-device-only (needs a host) or may only stream after a
handshake — note that in docs/RESEARCH.md and we'll adapt.

Press Ctrl-C to stop.
"""
import sys, time, argparse
try:
    import rtmidi
except ImportError:
    sys.exit("python-rtmidi not installed.  Run:  pip install python-rtmidi")

# Substrings we'll try to auto-match an input port on. Nano Cortex / Neural DSP
# have not been confirmed yet — add whatever the OS reports once you see --list.
GUESS = ("nano", "cortex", "neural", "dsp")

# Common MIDI status decodes, so a Program Change (likely preset select) is
# obvious in the log even before we know the SysEx layout.
def status_name(b0):
    hi = b0 & 0xF0
    return {
        0x80: "NoteOff", 0x90: "NoteOn", 0xA0: "PolyAT", 0xB0: "CC",
        0xC0: "ProgramChange", 0xD0: "ChanAT", 0xE0: "PitchBend",
    }.get(hi, None)


def find_port(midi, want):
    ports = midi.get_ports()
    if want:
        for i, name in enumerate(ports):
            if want.lower() in name.lower():
                return i, name
    for i, name in enumerate(ports):
        if any(g in name.lower() for g in GUESS):
            return i, name
    return (0, ports[0]) if ports else (None, None)


def decode(b, raw):
    hexs = ' '.join(f'{x:02X}' for x in b)
    if raw:
        return hexs
    if not b:
        return None
    if b[0] == 0xF0:
        # Generic SysEx: pull out the manufacturer ID region so we can start
        # identifying Neural DSP's header vs. Kemper's 00 20 33.
        if len(b) >= 4:
            mid = ' '.join(f'{x:02X}' for x in b[1:4])
            return f'SysEx  mfr=[{mid}] len={len(b)}  {hexs}'
        return f'SysEx  {hexs}'
    name = status_name(b[0])
    ch = (b[0] & 0x0F) + 1
    if name == "ProgramChange" and len(b) >= 2:
        return f'PC     ch{ch} prog={b[1]:<3}  {hexs}'
    if name == "CC" and len(b) >= 3:
        return f'CC     ch{ch} cc={b[1]:<3} val={b[2]:<3}  {hexs}'
    if name:
        return f'{name:<12} ch{ch}  {hexs}'
    return f'MIDI   {hexs}'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default=None, help="input port name substring")
    ap.add_argument("--list", action="store_true", help="list ports and exit")
    ap.add_argument("--raw", action="store_true", help="print raw, no dedup")
    ap.add_argument("--log", default=None, help="append raw hex to this file")
    args = ap.parse_args()

    mi = rtmidi.MidiIn()
    if args.list:
        for i, n in enumerate(mi.get_ports()):
            print(f"[{i}] {n}")
        return

    idx, name = find_port(mi, args.port)
    if idx is None:
        sys.exit("No MIDI input ports found. Is the Nano Cortex connected & powered?\n"
                 "If it's USB-device-only it won't appear as a port on this computer.")
    mi.open_port(idx)
    mi.ignore_types(sysex=False, timing=True, active_sense=True)

    logf = open(args.log, "a") if args.log else None
    print(f"capturing on: {name}")
    print("Change presets / toggle effects / open the tuner on the device, watch the log.")
    print("If nothing appears, note it in docs/RESEARCH.md (device may need a host or handshake).\n")

    last = None
    try:
        while True:
            m = mi.get_message()
            if m:
                b = m[0]
                line = decode(b, args.raw)
                if logf:
                    logf.write(time.strftime('%H:%M:%S ') + ' '.join(f'{x:02X}' for x in b) + '\n')
                    logf.flush()
                if line and (args.raw or line != last):
                    print(time.strftime('%H:%M:%S'), line, flush=True)
                    last = line
            else:
                time.sleep(0.002)
    except KeyboardInterrupt:
        print("\nstopped.")
    finally:
        if logf:
            logf.close()


if __name__ == '__main__':
    main()
