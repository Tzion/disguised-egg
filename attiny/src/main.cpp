#include <Arduino.h>
#include "animations.h"
#include "rtc.h"

// ─── Compile-time switches ─────────────────────────────────────────────────
// __AVR_ATtiny85__ / __AVR_ATtiny84__ / __AVR__ are predefined by avr-gcc
// from the board in platformio.ini (the sim defines __AVR_ATtiny85__ itself).
// USE_RTC / USE_LIGHT_SENSOR are build flags in platformio.ini. Without
// USE_RTC, rtc.cpp stubs readRtc() as invalid, so the egg stays on.
// LIGHT_SENSOR_PULLUP (test only) turns on PB3's internal pull-up.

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

#ifdef __AVR__
#include <avr/sleep.h>
#include <avr/wdt.h>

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

// Keep the R, G, B order — the sim logs one color per blue write.
void writeRgb(uint8_t r, uint8_t g, uint8_t b)
{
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
// Blue blinks: 1 + reading/100 (daylight → up to 11).
// Reading ≤ 1 (dark or disconnected) reports failure → red blinks follow.
static bool lightSensorSanityGesture()
{
    uint16_t reading = analogRead(LIGHT_SENSOR_PIN);
    for (uint8_t i = 0; i <= reading / 100; i++) {
        digitalWrite(BLUE_PIN, HIGH);
        delay(100);
        digitalWrite(BLUE_PIN, LOW);
        delay(100);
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
#ifdef LIGHT_SENSOR_PULLUP
    pinMode(LIGHT_SENSOR_PIN, INPUT_PULLUP);
#endif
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
    if (inQuietWindow()) {
        writeRgb(0, 0, 0);
        sleep8s();   // recheck every ~8 s
        return;
    }

    hueRandomWalk(inQuietWindow);
    if (random(100) < 13) burst();
    if (random(100) < 21) heartbeat();
}
