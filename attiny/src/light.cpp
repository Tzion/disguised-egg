#include "light.h"

// Threshold: T = zero + √((min − zero + 1) × (max − zero))
//   zero     = lowest measurement ever: the sensor's dark offset (pull-up)
//   min, max = darkest and brightest hourly average of the last 24 hours
// T is the log-scale middle between the darkest and brightest hour, both
// measured from zero. Light changes exponentially at dusk, so the log middle
// lands at dusk-level light whatever the sensor's position or offset.
//
// Floor: T is at least 1/THRESHOLD_FLOOR of the way from zero to max. Without
// it T sits only ~40 lux above darkness, so a street lamp or stage light that
// is on for part of the night looks like day.
//
// Turning on is fast: DARK_TO_TURN_ON measurements in a row below T.
// Turning off is slow: every measurement of the last hour must be above T.
// So dusk, short flashes and a loose contact (reads 1023) can't turn it off.

const uint8_t  HOURS = 24;
const uint16_t MIN_CONTRAST = 20;      // max − min below this → no real day/night seen
const uint8_t  DARK_TO_TURN_ON = 2;
const uint8_t  THRESHOLD_FLOOR = 4;    // T − zero ≥ (max − zero) / 4

static uint16_t lastHour[LIGHT_MEASUREMENTS_PER_HOUR];  // ring of recent measurements
static uint8_t  lastHourIndex = 0;
static uint8_t  lastHourCount = 0;

static uint16_t hourly[HOURS];         // ring of hourly averages
static uint8_t  hourlyIndex = 0;
static uint8_t  hourlyCount = 0;

static uint16_t zero = 1023;
static uint8_t  darkStreak = 0;
static bool     isDay = false;

bool updateDaylight(uint16_t measurement)
{
    if (measurement == LIGHT_NO_SENSOR) return false;
    if (measurement < zero) zero = measurement;

    lastHour[lastHourIndex] = measurement;
    lastHourIndex = (lastHourIndex + 1) % LIGHT_MEASUREMENTS_PER_HOUR;
    if (lastHourCount < LIGHT_MEASUREMENTS_PER_HOUR) lastHourCount++;

    uint32_t hourSum = 0;
    uint16_t hourMin = 1023;
    for (uint8_t i = 0; i < lastHourCount; i++) {
        hourSum += lastHour[i];
        hourMin = min(hourMin, lastHour[i]);
    }
    uint16_t hourAverage = hourSum / lastHourCount;

    if (lastHourIndex == 0) {   // a full hour of measurements → store its average
        hourly[hourlyIndex] = hourAverage;
        hourlyIndex = (hourlyIndex + 1) % HOURS;
        if (hourlyCount < HOURS) hourlyCount++;
    }

    uint16_t minHour = 1023, maxHour = 0;
    for (uint8_t i = 0; i < hourlyCount; i++) {
        minHour = min(minHour, hourly[i]);
        maxHour = max(maxHour, hourly[i]);
    }

    if (hourlyCount == 0 || maxHour - minHour < MIN_CONTRAST) {
        darkStreak = 0;
        return isDay = false;
    }

    // Brighter than T ⇔ (value − zero)² > (min − zero + 1) × (max − zero).
    // Squaring avoids a square root. zero ≤ every value, so no underflow.
    uint32_t limit = (uint32_t)(minHour - zero + 1) * (maxHour - zero);
    uint32_t floorT = (maxHour - zero) / THRESHOLD_FLOOR;
    if (limit < floorT * floorT) limit = floorT * floorT;
    uint32_t now   = measurement - zero;
    uint32_t dimmest = hourMin - zero;

    if (isDay) {
        darkStreak = (now * now > limit) ? 0 : darkStreak + 1;
        if (darkStreak >= DARK_TO_TURN_ON) {
            isDay = false;
            darkStreak = 0;
        }
    } else if (lastHourCount == LIGHT_MEASUREMENTS_PER_HOUR && dimmest * dimmest > limit) {
        isDay = true;
    }
    return isDay;
}
