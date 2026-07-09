// Custom TinyUSB config: enlarge the USB-MIDI FIFOs before the framework's
// tusb_config.h maps them from sdkconfig. The stock 64-byte RX buffer overflows
// on bursts and stalls TinyUSB, freezing the display (hard-won lesson from
// kpp-monitor). Adafruit's midi_device.c is compiled from source here, so
// overriding the sizes actually takes effect.
//
// Wired up via  -D CFG_TUSB_CONFIG_FILE=\"nano_tusb_config.h\"  in platformio.ini.
#pragma once

// The framework's tusb_config.h defines:
//   CFG_TUD_MIDI_RX_BUFSIZE  CONFIG_TINYUSB_MIDI_RX_BUFSIZE
// which sdkconfig sets to 64. Predefine the CONFIG_* symbols so that mapping
// resolves to our larger sizes.
#undef  CONFIG_TINYUSB_MIDI_RX_BUFSIZE
#define CONFIG_TINYUSB_MIDI_RX_BUFSIZE 512
#undef  CONFIG_TINYUSB_MIDI_TX_BUFSIZE
#define CONFIG_TINYUSB_MIDI_TX_BUFSIZE 256

// Pull in the framework's stock config (uses the CONFIG_* values above).
#include_next "tusb_config.h"

// Belt and suspenders: also force the final macros in case the header used
// literals rather than the CONFIG_* symbols.
#undef  CFG_TUD_MIDI_RX_BUFSIZE
#define CFG_TUD_MIDI_RX_BUFSIZE 512
#undef  CFG_TUD_MIDI_TX_BUFSIZE
#define CFG_TUD_MIDI_TX_BUFSIZE 256

// NOTE: this header is #include'd from TinyUSB's C sources, so no C++-only
// constructs here (an earlier static_assert broke the C compile). To confirm the
// override took, static_assert on CFG_TUD_MIDI_RX_BUFSIZE from a .cpp instead.
