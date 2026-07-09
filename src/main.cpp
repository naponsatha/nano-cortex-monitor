// =============================================================================
//  Nano Cortex Monitor  -  ESP32-S3 USB display for the Neural DSP Nano Cortex
// -----------------------------------------------------------------------------
//  STATUS: RESEARCH PHASE. The Nano Cortex USB topology and MIDI protocol are
//  NOT yet known (see docs/RESEARCH.md). This firmware is a discovery harness,
//  not the final monitor: it presents as a class-compliant USB-MIDI *device*
//  and shows, live on the LCD, every MIDI message that arrives — status, hex,
//  and running counters — so we can watch what the device sends when we change
//  presets / toggle effects / open the tuner. Once the protocol is captured,
//  swap the raw-dump view for a real rig/effect/tuner layout (crib the Version B
//  layout + the nano_protocol.h decode from kpp-monitor).
//
//  The five hard-won kpp-monitor freeze fixes are baked in from the start
//  (see CLAUDE.md "Hard-won lessons"): no delay() in loop, enlarged RX FIFO,
//  full RX drain gated on mount, ST7789 bus keep-alive heartbeat, and a MIDI
//  parser desync watchdog.
//
//  Primary board:  LilyGO T-Display-S3 (ESP32-S3 + 1.9" ST7789 170x320, USB-C).
//  Libraries:  Adafruit TinyUSB, MIDI Library (FortySevenEffects), LovyanGFX.
// =============================================================================

#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <MIDI.h>

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// =============================================================================
//  Display driver  -  LilyGO T-Display-S3 (ST7789, 8-bit parallel bus)
//  Pin map lifted verbatim from kpp-monitor (same board).
// =============================================================================
class LGFX_TDisplayS3 : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789  _panel;
    lgfx::Bus_Parallel8 _bus;
    lgfx::Light_PWM     _light;
public:
    LGFX_TDisplayS3() {
        {   auto c = _bus.config();
            c.freq_write = 20000000;
            c.pin_wr = 8;  c.pin_rd = 9;  c.pin_rs = 7;          // RS = D/C
            c.pin_d0 = 39; c.pin_d1 = 40; c.pin_d2 = 41; c.pin_d3 = 42;
            c.pin_d4 = 45; c.pin_d5 = 46; c.pin_d6 = 47; c.pin_d7 = 48;
            _bus.config(c); _panel.setBus(&_bus);
        }
        {   auto c = _panel.config();
            c.pin_cs = 6; c.pin_rst = 5; c.pin_busy = -1;
            c.panel_width  = 170; c.panel_height = 320;
            c.offset_x = 35;      c.offset_y = 0;                 // 170px ST7789 window
            c.readable = false;   c.invert = true;
            c.rgb_order = false;  c.dlen_16bit = false; c.bus_shared = false;
            _panel.config(c);
        }
        {   auto c = _light.config();
            c.pin_bl = 38; c.freq = 44100; c.pwm_channel = 7;
            _light.config(c); _panel.setLight(&_light);
        }
        setPanel(&_panel);
    }
};
static LGFX_TDisplayS3 panel;
static LGFX_Sprite lcd(&panel);   // off-screen back buffer -> one pushSprite -> no flicker

static const int TDISPLAYS3_POWER_PIN = 15;   // must be HIGH to power the LCD
static const int SCR_W = 320, SCR_H = 170;    // landscape

// =============================================================================
//  USB-MIDI device
// =============================================================================
Adafruit_USBD_MIDI usb_midi;
MIDI_CREATE_INSTANCE(Adafruit_USBD_MIDI, usb_midi, MIDI);

// Confirm the enlarged RX FIFO override (nano_tusb_config.h) actually took —
// a plain -D on this framework silently doesn't (kpp-monitor lesson #2). Checked
// here in a .cpp because the config header is also pulled into TinyUSB's C code.
static_assert(CFG_TUD_MIDI_RX_BUFSIZE >= 512, "MIDI RX FIFO override did not take");

// =============================================================================
//  Capture state — this is the whole app during research phase.
// =============================================================================
static const int CAP_MAX = 9;                 // fits on screen with 8px font
static char capLines[CAP_MAX][40];
static int  capN = 0;

static volatile uint32_t g_msgCount   = 0;    // total MIDI messages seen
static volatile uint32_t g_sysexCount = 0;    // complete SysEx frames seen (also feeds watchdog)
static volatile bool     midiSeen     = false;
static volatile bool     dirty        = true;

static void capPush(const char* s) {
    if (capN > 0 && strncmp(capLines[capN-1], s, sizeof(capLines[0])) == 0) return; // dedup
    if (capN == CAP_MAX) {
        for (int i = 1; i < CAP_MAX; ++i) memcpy(capLines[i-1], capLines[i], sizeof(capLines[0]));
        capN--;
    }
    strncpy(capLines[capN], s, sizeof(capLines[0]) - 1);
    capLines[capN][sizeof(capLines[0]) - 1] = 0;
    capN++;
    midiSeen = true;
    dirty = true;
}

// ---- Handlers: log everything. No protocol assumptions yet. ------------------
void handleSysEx(byte* data, unsigned len) {
    g_sysexCount++;                           // desync watchdog counts complete frames
    g_msgCount++;
    // Show manufacturer ID region (bytes 1..3) so we can start telling Neural
    // DSP's header apart, plus a few payload bytes. Kemper is 00 20 33 — Neural
    // DSP will differ.
    char s[40]; int o = 0;
    o += snprintf(s + o, sizeof(s) - o, "SX ");
    int n = (len < 10u) ? (int)len : 10;
    for (int i = 0; i < n && o < (int)sizeof(s) - 3; ++i)
        o += snprintf(s + o, sizeof(s) - o, "%02X ", data[i]);
    capPush(s);
}
void handleCC(byte ch, byte num, byte val) {
    g_msgCount++;
    char s[40]; snprintf(s, sizeof(s), "CC ch%d #%d=%d", ch, num, val); capPush(s);
}
void handlePC(byte ch, byte num) {            // likely the preset-select signal
    g_msgCount++;
    char s[40]; snprintf(s, sizeof(s), "PC ch%d prog=%d", ch, num); capPush(s);
}
void handleNoteOn(byte ch, byte note, byte vel) {
    g_msgCount++;
    char s[40]; snprintf(s, sizeof(s), "NON ch%d n=%d v=%d", ch, note, vel); capPush(s);
}

// =============================================================================
//  Rendering — raw capture view + live counters
// =============================================================================
static uint16_t rgb565(uint32_t c) {
    uint8_t r=(c>>16)&0xFF, g=(c>>8)&0xFF, b=c&0xFF;
    return ((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3);
}

extern volatile bool g_beat;

static void render() {
    lcd.fillScreen(rgb565(0x0E1114));
    lcd.setTextSize(1);

    // Header + heartbeat dot (blinks ~1 Hz; also keeps the ST7789 bus warm).
    lcd.setTextColor(rgb565(0x5BD6FF), rgb565(0x0E1114));
    lcd.drawString("NANO CORTEX capture", 4, 3);
    uint32_t dotCol = !midiSeen ? 0x2A2D33u : (g_beat ? 0x3DFF7Au : 0x0E3A22u);
    lcd.fillCircle(SCR_W - 6, 6, 3, rgb565(dotCol));

    // Counters row.
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "msg=%lu  sysex=%lu",
             (unsigned long)g_msgCount, (unsigned long)g_sysexCount);
    lcd.setTextColor(rgb565(0x8B8F98), rgb565(0x0E1114));
    lcd.drawString(hdr, 4, 15);

    // Log lines.
    lcd.setTextColor(rgb565(0xE7E8EC), rgb565(0x0E1114));
    for (int i = 0; i < capN; ++i) lcd.drawString(capLines[i], 4, 30 + i * 15);
    if (capN == 0) {
        lcd.setTextColor(rgb565(0x6B6F78), rgb565(0x0E1114));
        lcd.drawString("(waiting for MIDI - change a preset)", 4, 30);
        lcd.drawString("nothing? device may need a USB host", 4, 45);
        lcd.drawString("or a handshake. see docs/RESEARCH.md", 4, 60);
    }

    lcd.pushSprite(0, 0);
}

// =============================================================================
//  setup / loop
// =============================================================================
void setup() {
    pinMode(TDISPLAYS3_POWER_PIN, OUTPUT);
    digitalWrite(TDISPLAYS3_POWER_PIN, HIGH);     // power the LCD (T-Display-S3)

    panel.init();
    panel.setRotation(3);                          // landscape 320x170
    panel.setBrightness(200);

    lcd.setColorDepth(16);
    lcd.setPsram(true);
    lcd.createSprite(SCR_W, SCR_H);

    usb_midi.setStringDescriptor("Nano Cortex Monitor");
    MIDI.begin(MIDI_CHANNEL_OMNI);
    MIDI.setHandleSystemExclusive(handleSysEx);
    MIDI.setHandleControlChange(handleCC);
    MIDI.setHandleProgramChange(handlePC);
    MIDI.setHandleNoteOn(handleNoteOn);
    MIDI.turnThruOff();

    render();
    // Don't block boot waiting for enumeration; poll/draw catch up once mounted.
    uint32_t t0 = millis();
    while (!TinyUSBDevice.mounted() && millis() - t0 < 800) delay(10);
}

volatile bool g_beat = false;                  // heartbeat blink (alive-dot + bus keep-alive)

void loop() {
    uint32_t now = millis();

    // Gate all MIDI I/O on mount; re-arm on remount (fix #3).
    static bool wasMounted = false;
    bool mounted = TinyUSBDevice.mounted();
    if (mounted && !wasMounted) { dirty = true; }
    wasMounted = mounted;

    if (mounted) {
        // Drain the RX FIFO fully every loop, capped to avoid an infinite spin
        // (fix #1 no delay + fix #3 drain). The enlarged 512 B FIFO (fix #2,
        // nano_tusb_config.h) absorbs bursts the stock 64 B buffer overflowed on.
        for (int i = 0; i < 512 && MIDI.read(); ++i) { }

        // MIDI parser desync watchdog (fix #5). If complete SysEx frames stall
        // for ~4 s while the link has been live, the FortySevenEffects parser is
        // likely wedged mid-frame — reset its state machine. (Harmless before we
        // know the protocol; keeps the harness honest during long captures.)
        static uint32_t lastFrames = 0, lastFrameAt = 0, lastKick = 0;
        if (g_sysexCount != lastFrames) { lastFrames = g_sysexCount; lastFrameAt = now; }
        if (midiSeen && now - lastFrameAt >= 4000 && now - lastKick >= 2000) {
            lastKick = now; lastFrameAt = now;
            MIDI.begin(MIDI_CHANNEL_OMNI);     // reset parser state machine
        }
    }

    // Heartbeat: flip blink + force a redraw every 500 ms. Animates the alive-dot
    // AND keeps the ST7789 parallel bus warm — an idle bus stalls and the next
    // pushSprite hangs (fix #4).
    static uint32_t lastBeat = 0;
    if (now - lastBeat >= 500) { lastBeat = now; g_beat = !g_beat; dirty = true; }

    static uint32_t lastDraw = 0;
    if (dirty && now - lastDraw >= 25) { dirty = false; lastDraw = now; render(); }
}
