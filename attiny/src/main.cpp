#include <Arduino.h>
#include "animations.h"
#include "rtc.h"
#include "light.h"

// ─── Compile-time switches ─────────────────────────────────────────────────
// __AVR_ATtiny85__ / __AVR_ATtiny84__ / __AVR__ are predefined by avr-gcc
// from the board in platformio.ini (the sim defines __AVR_ATtiny85__ itself).
// USE_RTC / USE_LIGHT_SENSOR are build flags in platformio.ini. Without
// USE_RTC, rtc.cpp stubs readRtc() as invalid, so the egg stays on.
// LIGHT_TEST_TIMING (test only) measures light every 8 s instead of 5 min,
// so an "hour" of the light logic takes ~1.6 min.

#if defined(USE_RTC) && defined(USE_LIGHT_SENSOR)
#error "USE_RTC and USE_LIGHT_SENSOR both need PB3 — pick one"
#endif

#if defined(__AVR_ATtiny85__)
const uint8_t RED_PIN = 0;   // PB0, physical pin 5 (also MOSI — flickers during upload)
const uint8_t GREEN_PIN = 1; // PB1, physical pin 6 (also MISO — flickers during upload)
const uint8_t BLUE_PIN = 4;  // PB4, physical pin 3 — PWM only, no ISP conflict
const uint8_t LIGHT_SENSOR_PIN = A3; // PB3, physical pin 2 — ADC3, TEMT6000 SIG
#elif defined(__AVR_ATtiny84__) || defined(__AVR_ATtiny84A__)
// PlatformIO's tinyX4 variant uses this Arduino-code → AVR-pin mapping.
// PWM (analogWrite) works on code pins 2, 3, 4, 5 only.
const uint8_t RED_PIN = 2;   // PB2, physical pin 5 — OC0A PWM, no ISP conflict
const uint8_t GREEN_PIN = 3; // PA7, physical pin 6 — OC0B PWM, no ISP conflict
const uint8_t BLUE_PIN = 5;  // PA5, physical pin 8 — OC1B PWM, also MISO (flickers during upload)
#else
#error "Unsupported ATtiny — add pin definitions"
#endif

static uint32_t sleptMs = 0;   // millis() stops in power-down sleep; sleep8s() adds its time

#ifdef __AVR__
#include <avr/sleep.h>
#include <avr/wdt.h>

#ifndef WDTCSR
#define WDTCSR WDTCR   // ATtiny85 name for the watchdog control register
#endif

ISR(WDT_vect) {}   // watchdog only wakes the chip — no reset

// Power-down sleep for ~8 s (well under 1 mA instead of ~4 mA busy-waiting).
// The ADC is left on, as the core sets it up, so analogRead() always works.
static void sleep8s()
{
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
    sleptMs += 8000;
}
#else
static void sleep8s() { delay(8000); sleptMs += 8000; }   // host simulator
#endif
// ───────────────────────────────────────────────────────────────────────────

// 8-bit HSV→RGB. h/s/v all 0–255. Standard integer algorithm.
static void hsvToRgb(uint8_t h, uint8_t s, uint8_t v,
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

static uint8_t shownR, shownG, shownB;   // current color, restored after a light measurement

// Keep the R, G, B order — the sim logs one color per blue write.
void writeRgb(uint8_t r, uint8_t g, uint8_t b)
{
    shownR = r; shownG = g; shownB = b;
    analogWrite(RED_PIN, r);
    analogWrite(GREEN_PIN, g);
    analogWrite(BLUE_PIN, b);
}

void showHsv(uint8_t h, uint8_t s, uint8_t v)
{
    uint8_t r, g, b;
    hsvToRgb(h, s, v, r, g, b);
    writeRgb(r, g, b);
}

#ifdef USE_LIGHT_SENSOR
#ifdef LIGHT_TEST_TIMING
const uint32_t MEASURE_INTERVAL_MS = 8000; // 8 second interval for testing
#else
const uint32_t MEASURE_INTERVAL_MS = 5UL * 60 * 1000;   // 5 minute interval (12 per hour)
#endif
const uint8_t READS_PER_MEASUREMENT = 96;   // ~10 ms: one 100 Hz flicker cycle of mains lights
const uint16_t SATURATED = 1000;     // pull-up reading this high = bright light OR disconnected
const int      REFILLED = 400;       // drive-low read above this = a connected sensor refilled the pin

// Disconnect check, only meaningful when the pull-up reading is saturated
// (bright light and a loose wire both read ~1023). Force the pin to 0 V, let
// go, and see if something pulls it back up:
//   connected, bright → the sensor refills the pin in µs → reads high (818–1017)
//   loose wire        → nothing refills it             → stays ~0 (0–107)
// The read must come right after letting go: a loose wire drifts up within ms.
static bool sensorDisconnected()
{
    digitalWrite(LIGHT_SENSOR_PIN, LOW);     // value 0 (on an input this just means pull-up off)
    pinMode(LIGHT_SENSOR_PIN, OUTPUT);       // drive 0 V: the pull-down, empties the wire
    analogRead(LIGHT_SENSOR_PIN);            // reads 0; empties the ADC's sampling capacitor too
    pinMode(LIGHT_SENSOR_PIN, INPUT);        // let go: nothing on the chip side holds the pin
    return analogRead(LIGHT_SENSOR_PIN) < REFILLED;   // still ~0 → nothing refilled it → disconnected
}

// One measurement: pull-up on, average many ADC reads, pull-up off.
// Returns LIGHT_NO_SENSOR if SIG is disconnected.
static uint16_t readLight()
{
    pinMode(LIGHT_SENSOR_PIN, INPUT_PULLUP);
    delay(1);              // let the sensor and pull-up settle
    uint32_t sum = 0;
    for (uint8_t i = 0; i < READS_PER_MEASUREMENT; i++) sum += analogRead(LIGHT_SENSOR_PIN);
    pinMode(LIGHT_SENSOR_PIN, INPUT);
    uint16_t measurement = sum / READS_PER_MEASUREMENT;
    // Only ask when saturated: in the dark a connected sensor also reads ~0 after drive-low.
    if (measurement >= SATURATED && sensorDisconnected()) return LIGHT_NO_SENSOR;
    return measurement;
}

// LED off while measuring (~11 ms), so the egg doesn't see its own light.
static uint16_t measureLight()
{
    uint8_t r = shownR, g = shownG, b = shownB;
    writeRgb(0, 0, 0);
    uint16_t measurement = readLight();
    writeRgb(r, g, b);
    return measurement;
}

static bool daylight = false;
static uint32_t lastMeasureMs = 0;

// Quiet = daylight. Measures every MEASURE_INTERVAL_MS; reuses the answer in between.
static bool quiet()
{
    uint32_t now = millis() + sleptMs;
    if (now - lastMeasureMs >= MEASURE_INTERVAL_MS) {
        lastMeasureMs = now;
        daylight = updateDaylight(measureLight());
    }
    return daylight;
}
#else
// Quiet window: daytime in Spain (07:10 – 21:00 Spain local = 08:10 – 22:00 RTC).
// The egg is deployed in Spain (CEST, UTC+2); the RTC holds Israel time
// (IDT, UTC+3) — 1 hour ahead of Spain. Spain sunrise 06:48, sunset 21:48;
// we go dark 22 min after sunrise and come back on 48 min before sunset.
//
// If the RTC didn't ACK / returned garbage we fail OPEN — keep gestures
// running rather than freezing the egg dark on a bad bus.
static const int QUIET_START_MIN_OF_DAY = 8 * 60 + 10;   // 08:10 RTC (07:10 Spain)
static const int QUIET_END_MIN_OF_DAY   = 22 * 60;        // 22:00 RTC (21:00 Spain)

static bool quiet()
{
    Time t = readRtc();
    if (!t.valid) return false;
    int minOfDay = t.h * 60 + t.m;
    return minOfDay >= QUIET_START_MIN_OF_DAY && minOfDay < QUIET_END_MIN_OF_DAY;
}
#endif

#ifdef USE_RTC
static bool rtcSanityGesture()
{
    Time time = readRtc();
    if (time.valid)
    {
        for (uint8_t i = 0; i <= ((time.s % 10)*2); i++)
        {
            digitalWrite(GREEN_PIN, HIGH);
            delay(150);
            digitalWrite(GREEN_PIN, LOW);
            delay(150);
        }
        return true;
    }
    return false;
}
#endif

#ifdef USE_LIGHT_SENSOR
// Blue blinks: 1 + reading/100 (dark ≈ 3 with the pull-up, daylight → up to 11).
// Disconnected, or reading ≤ 1 (SIG shorted to GND), reports failure → red blinks follow.
static bool lightSensorSanityGesture()
{
    uint16_t reading = readLight();
    if (reading == LIGHT_NO_SENSOR) return false;
    for (uint8_t i = 0; i <= reading / 100; i++) {
        digitalWrite(BLUE_PIN, HIGH);
        delay(170);
        digitalWrite(BLUE_PIN, LOW);
        delay(180);
    }
    return reading > 1;
}
#endif

// Startup blinks showing the state of the configured sensor.
static void sanity()
{
    bool ok = false;
#ifdef USE_RTC
    ok = rtcSanityGesture();
#endif
#ifdef USE_LIGHT_SENSOR
    ok = lightSensorSanityGesture();
#endif
    if (!ok)
    {
        for (uint8_t i = 0; i < 4; i++)
        {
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

    sanity();
}

void loop()
{
    if (quiet()) {
        writeRgb(0, 0, 0);
        sleep8s();   // recheck every ~8 s
        return;
    }

#ifdef LIGHT_TEST_TIMING
    blink();   // test mode: cyan, green, off, blue (4.8 s) → a measurement every 2nd blink (~9.6 s)
#else
    hueRandomWalk(quiet);
    if (random(100) < 13) burst();
    if (random(100) < 21) heartbeat();
#endif
}
