#include <Arduino.h>
#include "rtc.h"
#ifdef __AVR__
#include <avr/sleep.h>
#include <avr/wdt.h>
#endif

#if defined(__AVR_ATtiny85__)
const uint8_t RED_PIN = 0;   // PB0, physical pin 5 (also MOSI — flickers during upload)
const uint8_t GREEN_PIN = 1; // PB1, physical pin 6 (also MISO — flickers during upload)
const uint8_t BLUE_PIN = 4;  // PB4, physical pin 3 — PWM only, no ISP conflict
#elif defined(__AVR_ATtiny84__) || defined(__AVR_ATtiny84A__)
// PlatformIO's tinyX4 variant uses this Arduino-code → AVR-pin mapping.
// PWM (analogWrite) works on code pins 2, 3, 4, 5 only.
const uint8_t RED_PIN = 2;   // PB2, physical pin 5 — OC0A PWM, no ISP conflict
const uint8_t GREEN_PIN = 3; // PA7, physical pin 6 — OC0B PWM, no ISP conflict
const uint8_t BLUE_PIN = 5;  // PA5, physical pin 8 — OC1B PWM, also MISO (flickers during upload)
#else
#error "Unsupported ATtiny — add pin definitions"
#endif


// Busy-wait iterations between ±1 hue steps. NOT milliseconds.
// Need `long` because values above 32767 overflow AVR's 16-bit `int`.
const long MIN_STEP_DELAY = 12900;
const long MAX_STEP_DELAY = 83800;

// HSV outer bounds. Each WalkBounds picks a sub-range inside these.
const uint8_t MIN_SAT = 180;   // below this colors lose identity (look gray)
const uint8_t MIN_VAL = 199; 

// How many walks reuse the same WalkBounds before a new one is sampled.
const int MIN_WALKS_PER_BOUNDS = 3;
const int MAX_WALKS_PER_BOUNDS = 24;

// Burst gesture: short, dramatic flashing. Each call randomises within
// these bounds. Worst case ≈ 3s (random() upper bounds are exclusive).
const int     MIN_BURST_STEPS    = 15;
const int     MAX_BURST_STEPS    = 35;
const int     MIN_BURST_VIVID_MS = 20;
const int     MAX_BURST_VIVID_MS = 60;
const int     MIN_BURST_BLACK_MS = 10;
const int     MAX_BURST_BLACK_MS = 30;
const uint8_t BURST_MIN_SAT      = 200;

// Heartbeat gesture: smooth red-pink lub-dub with a never-black baseline.
const int     MIN_HEARTBEAT_BPM     = 50;
const int     MAX_HEARTBEAT_BPM     = 90;
const int     MIN_HEARTBEAT_MS      = 5000;
const int     MAX_HEARTBEAT_MS      = 30000;
const uint8_t HEARTBEAT_HUE_MIN     = 220;   // 220–255: magenta-red → pink-red
const uint8_t HEARTBEAT_SAT_MIN     = 150;   // lower sat = pinker
const uint8_t HEARTBEAT_SAT_MAX     = 240;
const uint8_t HEARTBEAT_BASELINE_V  = 40;    // floor brightness — never goes to 0

struct Hue {
    uint8_t current = 0;
    uint8_t target = 0;
    int8_t  direction = 1;
    long    stepDelay = 1000;
    uint8_t saturation = 255;
    uint8_t value = 255;
};

Hue hue;

// Per-walk param bounds. Refreshed every walksLeft walks via pickNewWalkBounds().
struct WalkBounds {
    int     walksLeft = 0;            // 0 → pick new bounds at next walk start
    long    minDelay = MIN_STEP_DELAY;
    long    maxDelay = MAX_STEP_DELAY;
    uint8_t minSat   = MIN_SAT;
    uint8_t maxSat   = 255;
    uint8_t minVal   = MIN_VAL;
    uint8_t maxVal   = 255;
};

WalkBounds bounds;

uint8_t counter;

// Quiet window: daytime in Spain (07:10 – 21:00 Spain local = 08:10 – 22:00 RTC).
// The egg is deployed in Spain (CEST, UTC+2); the RTC holds Israel time
// (IDT, UTC+3) — 1 hour ahead of Spain. Spain sunrise 06:48, sunset 21:48;
// we go dark 22 min after sunrise and come back on 48 min before sunset.
//
// If the RTC didn't ACK / returned garbage we fail OPEN — keep gestures
// running rather than freezing the egg dark on a bad bus.
static const int QUIET_START_MIN_OF_DAY = 8 * 60 + 10;   // 08:10 RTC (07:10 Spain)
static const int QUIET_END_MIN_OF_DAY   = 22 * 60;        // 22:00 RTC (21:00 Spain)

static bool inQuietWindow()
{
    Time t = readRtc();
    if (!t.valid) return false;
    int minOfDay = t.h * 60 + t.m;
    return minOfDay >= QUIET_START_MIN_OF_DAY && minOfDay < QUIET_END_MIN_OF_DAY;
}

#ifdef __AVR__
#ifndef WDTCSR
#define WDTCSR WDTCR   // ATtiny85 name for the watchdog control register
#endif

ISR(WDT_vect) {}   // watchdog only wakes the chip — no reset

// Power-down sleep for ~8 s (a few µA instead of ~4 mA busy-waiting).
static void sleep8s()
{
    ADCSRA &= ~_BV(ADEN);                       // ADC is unused; it draws current in sleep
    cli();
    MCUSR &= ~_BV(WDRF);                        // WDRF set would force reset mode
    WDTCSR = _BV(WDCE) | _BV(WDE);              // unlock prescaler change
    WDTCSR = _BV(WDIE) | _BV(WDP3) | _BV(WDP0); // interrupt mode, 8 s
    set_sleep_mode(SLEEP_MODE_PWR_DOWN);
    sleep_enable();
    sei();
    sleep_cpu();
    sleep_disable();
    wdt_disable();
}
#else
static void sleep8s() { delay(8000); }   // host simulator
#endif

void rtcSanityGesture()
{
    Time time = readRtc();
    if (time.valid)
    {
        for (uint8_t i = 0; i <= ((time.s % 10)*2); i++)
        {
            digitalWrite(RED_PIN, HIGH);
            delay(150);
            digitalWrite(RED_PIN, LOW);
            delay(150);
        }
    }
    else {
        for (uint8_t i = 0; i < 4; i++) {
            digitalWrite(RED_PIN, HIGH);
            delay(900);
            digitalWrite(RED_PIN, LOW);
            delay(500);
        }
    }
}

void setup()
{
    pinMode(RED_PIN, OUTPUT);
    pinMode(BLUE_PIN, OUTPUT);
    pinMode(GREEN_PIN, OUTPUT);
    rtcInit();
    delay(500); // bus settle

    Time now = readRtc();
    if (now.valid) {
        randomSeed((long)now.h * 3600 + (long)now.m * 60 + now.s);
    }

    rtcSanityGesture();
}


// 8-bit HSV→RGB. h/s/v all 0–255. Standard integer algorithm.
void hsvToRgb(uint8_t h, uint8_t s, uint8_t v,
              uint8_t& r, uint8_t& g, uint8_t& b)
{
    uint8_t region    = h / 43;
    uint8_t remainder = (h - region * 43) * 6;

    uint8_t p = ((uint16_t)v * (255 - s)) >> 8;
    uint8_t q = ((uint16_t)v * (255 - (((uint16_t)s * remainder) >> 8))) >> 8;
    uint8_t t = ((uint16_t)v * (255 - (((uint16_t)s * (255 - remainder)) >> 8))) >> 8;

    switch (region) {
        case 0:  r = v; g = t; b = p; break;
        case 1:  r = q; g = v; b = p; break;
        case 2:  r = p; g = v; b = t; break;
        case 3:  r = p; g = q; b = v; break;
        case 4:  r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
}

// Keep the R, G, B order — the sim logs one color per blue write.
static void writeRgb(uint8_t r, uint8_t g, uint8_t b)
{
    analogWrite(RED_PIN, r);
    analogWrite(GREEN_PIN, g);
    analogWrite(BLUE_PIN, b);
}

static void showHsv(uint8_t h, uint8_t s, uint8_t v)
{
    uint8_t r, g, b;
    hsvToRgb(h, s, v, r, g, b);
    writeRgb(r, g, b);
}

// Pick a fresh sub-range of bounds. Called when current bounds expire.
void pickNewWalkBounds()
{
    bounds.walksLeft = random(MIN_WALKS_PER_BOUNDS, MAX_WALKS_PER_BOUNDS);

    long delaySample1 = random(MIN_STEP_DELAY, MAX_STEP_DELAY);
    long delaySample2 = random(MIN_STEP_DELAY, MAX_STEP_DELAY);
    bounds.minDelay = min(delaySample1, delaySample2);
    bounds.maxDelay = max(delaySample1, delaySample2);

    int satSample1 = random(MIN_SAT, 256);
    int satSample2 = random(MIN_SAT, 256);
    bounds.minSat = min(satSample1, satSample2);
    bounds.maxSat = max(satSample1, satSample2);

    int valSample1 = random(MIN_VAL, 256);
    int valSample2 = random(MIN_VAL, 256);
    bounds.minVal = min(valSample1, valSample2);
    bounds.maxVal = max(valSample1, valSample2);
}

void hueRandomWalk()
{
    while (bounds.walksLeft > 0)
    {
        // Start a new walk: pick its target/direction/phase params
        hue.target     = random(256);
        hue.stepDelay  = random(bounds.minDelay, bounds.maxDelay);
        hue.direction  = random(2) ? -1 : 1;
        hue.saturation = random(bounds.minSat, bounds.maxSat);
        hue.value      = random(bounds.minVal, bounds.maxVal);

        // Drift current → target one step at a time
        while (hue.current != hue.target)
        {
            // Busy-wait. The empty asm stops the compiler from removing the loop.
            long waited = 0;
            while (++waited < hue.stepDelay) __asm__ __volatile__("");

            hue.current += hue.direction;  // uint8_t wraps around the colour wheel
            showHsv(hue.current, hue.saturation, hue.value);
        }

        bounds.walksLeft--;

        // Once per walk is enough — the quiet window has minute resolution.
        if (inQuietWindow()) return;
    }
    pickNewWalkBounds();
}

// One-shot dramatic gesture: rapid, non-smooth, vivid colour flashes with
// black gaps between. Blocking (uses delay()). ~1.5s on average.
void burst()
{
    int steps   = random(MIN_BURST_STEPS,    MAX_BURST_STEPS);
    int vividMs = random(MIN_BURST_VIVID_MS, MAX_BURST_VIVID_MS);
    int blackMs = random(MIN_BURST_BLACK_MS, MAX_BURST_BLACK_MS);

    for (int i = 0; i < steps; i++) {
        uint8_t h = random(256);
        uint8_t s = random(BURST_MIN_SAT, 256);
        showHsv(h, s, 255);
        delay(vividMs);

        writeRgb(0, 0, 0);
        delay(blackMs);
    }
}

// Smoothly fade brightness (V) from fromV to toV over durationMs, holding
// hue and saturation constant. Used by heartbeat() for gentle pulses.
static void fadeV(uint8_t h, uint8_t sat, uint8_t fromV, uint8_t toV, int durationMs)
{
    const int steps = 20;
    int stepMs = durationMs / steps;
    if (stepMs < 1) stepMs = 1;

    for (int i = 0; i <= steps; i++) {
        int v = (int)fromV + ((int)toV - (int)fromV) * i / steps;
        showHsv(h, sat, (uint8_t)v);
        delay(stepMs);
    }
}

// Heartbeat gesture: gentle lub-dub in red-pink tones with a faint baseline
// glow that never goes fully dark. Randomised tempo, duration, hue, sat.
void heartbeat()
{
    const int     RISE_MS  = 80;
    const int     FALL_MS  = 120;
    const int     GAP_MS   = 70;
    const uint8_t LUB_PEAK = 255;
    const uint8_t DUB_PEAK = 180;
    const int     FIXED_MS = (RISE_MS + FALL_MS) * 2 + GAP_MS;

    int bpm     = random(MIN_HEARTBEAT_BPM, MAX_HEARTBEAT_BPM);
    int totalMs = random(MIN_HEARTBEAT_MS,  MAX_HEARTBEAT_MS);
    uint8_t h   = random(HEARTBEAT_HUE_MIN, 256);
    uint8_t sat = random(HEARTBEAT_SAT_MIN, HEARTBEAT_SAT_MAX);

    int beatPeriodMs = 60000 / bpm;
    int restMs       = beatPeriodMs - FIXED_MS;
    int numBeats     = totalMs / beatPeriodMs;
    if (numBeats < 1) numBeats = 1;

    // Settle at baseline before the first beat
    showHsv(h, sat, HEARTBEAT_BASELINE_V);

    for (int i = 0; i < numBeats; i++) {
        // LUB
        fadeV(h, sat, HEARTBEAT_BASELINE_V, LUB_PEAK, RISE_MS);
        fadeV(h, sat, LUB_PEAK, HEARTBEAT_BASELINE_V, FALL_MS);

        delay(GAP_MS);

        // DUB
        fadeV(h, sat, HEARTBEAT_BASELINE_V, DUB_PEAK, RISE_MS);
        fadeV(h, sat, DUB_PEAK, HEARTBEAT_BASELINE_V, FALL_MS);

        if (restMs > 0) delay(restMs);
    }
}

// ─── Alternative algorithm: independent random walks in raw RGB space ─────
// Not invoked from loop() — keep here for comparison / quick switch-over.
// To use: replace hueRandomWalk() in loop() with three rgbRandomWalk calls.

struct Color {
    uint8_t pin;
    uint8_t current = 0;
    uint8_t target = 0;
    int8_t  direction = 1;
    long    stepDelay = 1000;
    long    stepWaited = 0;
    Color(uint8_t p) : pin(p) {}
};

Color red{RED_PIN};
Color green{GREEN_PIN};
Color blue{BLUE_PIN};

void rgbRandomWalk(Color& c)
{
    if (c.current == c.target) {
        c.target     = random(256);
        c.stepDelay  = random(MIN_STEP_DELAY, MAX_STEP_DELAY);
        c.stepWaited = 0;
        c.direction  = random(2) ? -1 : 1;
    }
    c.stepWaited++;
    if (c.stepWaited >= c.stepDelay) {
        c.current += c.direction;
        analogWrite(c.pin, c.current);
        c.stepWaited = 0;
    }
}

// Simple functions for sanity testing

void drift(uint8_t pin)
{
    counter = counter % 255;
    analogWrite(pin, counter);
    delay(10);
    counter++;
}

void blink()
{
    digitalWrite(RED_PIN, HIGH);
    digitalWrite(GREEN_PIN, HIGH);
    digitalWrite(BLUE_PIN, HIGH);
    delay(5000);
    digitalWrite(RED_PIN, LOW);
    digitalWrite(GREEN_PIN, LOW);
    digitalWrite(BLUE_PIN, LOW);
    delay(1000);
}

void loop()
{
    if (inQuietWindow()) {
        writeRgb(0, 0, 0);
        sleep8s();   // recheck every ~8 s
        return;
    }

    hueRandomWalk();
    if (random(100) < 13) burst();
    if (random(100) < 21) heartbeat();
}
