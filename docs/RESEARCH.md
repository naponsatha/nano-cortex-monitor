# Nano Cortex — protocol research

Log of what we learn capturing a real Neural DSP Nano Cortex. Fill in as we go.

## Open questions

- [ ] USB role: host or device? Does it power + feed the ESP32 like the Kemper?
- [ ] Does it expose USB-MIDI? Class-compliant?
- [ ] Manufacturer/header bytes for its SysEx (if any).
- [ ] Preset change → what message? (Program Change / SysEx / sense dump)
- [ ] Preset/rig NAME → address or string message.
- [ ] Effect blocks it has, and per-block on/off + type addresses.
- [ ] Tuner: engage flag + note + deviation addresses.
- [ ] Does it stream on its own, or need a handshake/beacon (like Kemper bidir)?
- [ ] Is there an open-source controller project to crib the protocol from?

## Capture setup

Nano Cortex → computer (USB). Python + `python-rtmidi`:

```bash
~/.pio-venv/bin/pip install python-rtmidi
~/.pio-venv/bin/python -c "import rtmidi; print(rtmidi.MidiIn().get_ports())"
```

Then adapt the kpp-monitor probe pattern: open the port, log every inbound
message, and change presets / toggle effects / open the tuner on the device to
see which bytes move.

## Findings

_(nothing captured yet)_

### Ports seen

### Preset change

### Effect state

### Tuner

### Handshake / streaming
