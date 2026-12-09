// Host test for the day/night logic in ../src/light.cpp.
//
// Build & run (from this folder):
//     g++ -std=c++17 -O2 -I. light_test.cpp -o light_test && ./light_test
//     ./light_test normal          # one scenario, with every on/off switch printed
//
// Feeds simulated days into updateDaylight(): one measurement every 5 min,
// pull-up readings (offset 200 + 0.8 × lux, saturating at 1023, ±2 noise),
// sunrise 06:00, sunset 18:00, exponential twilight. Power-up at 12:00.
//
// For each scenario it counts:
//   dark at night = outdoor < 10 lux and the egg is off  (must be 0)
//   lit by day    = outdoor > 1000 lux and the egg is on (battery cost)
// Exit code is non-zero if a scenario that must stay lit at night doesn't.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../src/light.cpp"

const int    MIN_PER_MEASUREMENT = 5;
const int    DAYS = 4;
const double POWER_UP = 12 * 60;                    // minutes of day 0
const double SUNRISE = 6 * 60, SUNSET = 18 * 60;    // minutes of day

// A disconnected SIG reads 1017–1022 with the pull-up on, the same as full
// daylight. readLight() in main.cpp tells them apart with the drive-low read
// (measured on the Nano: connected+bright 818–1017, disconnected 0–107) and
// returns LIGHT_NO_SENSOR. This test feeds that result; the hardware check
// itself can only be verified on the chip.
const uint16_t DISCONNECTED_READING = LIGHT_NO_SENSOR;

// Outdoor lux: 400 lux at sunrise/sunset, ×10 per hour into the day,
// ÷10 per 14 min into the night (~3 lux 30 min after sunset).
static double outdoorLux(double t)
{
    double m = fmod(t, 1440);
    double intoNight;   // minutes from the nearest sunrise/sunset; negative = daytime
    if (m >= SUNRISE && m <= SUNSET) {
        intoNight = -std::min(m - SUNRISE, SUNSET - m);
    } else {
        double afterSunset   = m > SUNSET ? m - SUNSET : m + 1440 - SUNSET;
        double beforeSunrise = m < SUNRISE ? SUNRISE - m : SUNRISE + 1440 - m;
        intoNight = std::min(afterSunset, beforeSunrise);
    }
    return intoNight <= 0 ? 400 * pow(10, -intoNight / 60.0)
                          : 400 * pow(10, -intoNight / 14.0);
}

static uint16_t pullupReading(double lux, int offset = 200)
{
    double r = offset + 0.8 * lux + (rand() % 5 - 2);
    return (uint16_t)std::max(0.0, std::min(1023.0, r));
}

struct Scenario {
    const char* name;
    const char* what;
    bool mustStayLitAtNight;   // false = known issue, reported but not failed
};

static const Scenario SCENARIOS[] = {
    {"normal",          "open site",                                         true},
    {"bag_evening",     "in a dark bag until 17:50, then out",               true},
    {"bag_noon",        "in a dark bag until 14:00, then out",               true},
    {"dim",             "sensor gets 6% of the light (shade, shell)",        true},
    {"street_lamp",     "15 lux all night",                                  true},
    {"overcast",        "days at 20% light",                                 true},
    {"flash",           "1023 for one measurement at 01:00 every night",     true},
    {"offset_265",      "pull-up offset 265 instead of 200",                 true},
    {"indoor",          "constant 300 lux, no night",                        true},
    {"shorted",         "SIG shorted to GND, reads 0",                       true},
    {"lamp_till_1am_40",  "40 lux lamp from 18:00 to 01:00 every night",     true},
    {"lamp_till_1am_100", "100 lux lamp from 18:00 to 01:00 every night",    true},
    {"lamp_till_1am_200", "200 lux lamp from 18:00 to 01:00 every night",    true},
    {"stage_100",         "100 lux stage light 21:00–02:00 every night",     true},
    {"festival_200",      "200 lux 21:00–02:00 on day 1 only",               true},
    {"new_lamp_100",      "100 lux all night from day 1 on",                 true},
    {"disconnect",      "SIG disconnected at 23:00 on day 1",                true},
    {"disconnect_boot", "SIG disconnected from power-up",                    true},
};

// Is minute-of-day m inside [from, to)? Handles windows that cross midnight.
static bool between(double m, double from, double to)
{
    return from <= to ? (m >= from && m < to) : (m >= from || m < to);
}

static uint16_t reading(const char* sc, double t)
{
    double lux = outdoorLux(t);
    double m = fmod(t, 1440);
    if (!strcmp(sc, "normal"))          return pullupReading(lux);
    if (!strcmp(sc, "bag_evening"))     return pullupReading(t < 17 * 60 + 50 ? 0 : lux);
    if (!strcmp(sc, "bag_noon"))        return pullupReading(t < 14 * 60 ? 0 : lux);
    if (!strcmp(sc, "dim"))             return pullupReading(lux * 0.06);
    if (!strcmp(sc, "street_lamp"))     return pullupReading(std::max(lux, 15.0));
    if (!strcmp(sc, "overcast"))        return pullupReading(lux * 0.2);
    if (!strcmp(sc, "flash"))           return m == 60 ? 1023 : pullupReading(lux);
    if (!strcmp(sc, "offset_265"))      return pullupReading(lux, 265);
    if (!strcmp(sc, "indoor"))          return pullupReading(300);
    if (!strcmp(sc, "shorted"))         return 0;
    if (!strcmp(sc, "lamp_till_1am_40"))  return pullupReading(lux + (between(m, 18 * 60, 60) ? 40 : 0));
    if (!strcmp(sc, "lamp_till_1am_100")) return pullupReading(lux + (between(m, 18 * 60, 60) ? 100 : 0));
    if (!strcmp(sc, "lamp_till_1am_200")) return pullupReading(lux + (between(m, 18 * 60, 60) ? 200 : 0));
    if (!strcmp(sc, "stage_100"))         return pullupReading(lux + (between(m, 21 * 60, 2 * 60) ? 100 : 0));
    if (!strcmp(sc, "festival_200"))      return pullupReading(lux + (t >= 1440 + 21 * 60 && t < 2 * 1440 + 2 * 60 ? 200 : 0));
    if (!strcmp(sc, "new_lamp_100"))      return pullupReading(lux + (t >= 1440 + 18 * 60 && between(m, 18 * 60, 6 * 60) ? 100 : 0));
    if (!strcmp(sc, "disconnect"))      return t >= 1440 + 23 * 60 ? DISCONNECTED_READING : pullupReading(lux);
    if (!strcmp(sc, "disconnect_boot")) return DISCONNECTED_READING;
    return 0;
}

// light.cpp keeps its state in file-level statics, so each scenario runs in
// its own process (see main).
static int runScenario(const Scenario& s, bool verbose)
{
    srand(1);
    int darkAtNight = 0, litByDay = 0;
    bool prevDay = false;
    if (verbose) printf("== %s: %s\n", s.name, s.what);

    for (int i = 0; i < DAYS * 1440 / MIN_PER_MEASUREMENT; i++) {
        double t = POWER_UP + i * MIN_PER_MEASUREMENT;
        uint16_t r = reading(s.name, t);
        bool day = updateDaylight(r);
        double lux = outdoorLux(t);
        if (lux < 10 && day)    darkAtNight += MIN_PER_MEASUREMENT;
        if (lux > 1000 && !day) litByDay += MIN_PER_MEASUREMENT;

        if (verbose && (i == 0 || day != prevDay)) {
            int m = (int)fmod(t, 1440);
            printf("  day %d %02d:%02d  %s  (reading %4u)\n", (int)(t / 1440), m / 60, m % 60,
                   day ? "OFF (day)  " : "ON  (night)", r);
        }
        prevDay = day;
    }

    bool fail = s.mustStayLitAtNight && darkAtNight > 0;
    printf("%-18s dark at night %5d min   lit by day %5d min / %d days   %s\n",
           s.name, darkAtNight, litByDay, DAYS,
           fail ? "FAIL" : (darkAtNight > 0 ? "known issue" : "ok"));
    return fail ? 1 : 0;
}

int main(int argc, char** argv)
{
    if (argc > 1) {
        for (const Scenario& s : SCENARIOS)
            if (!strcmp(s.name, argv[1])) return runScenario(s, argc < 3);   // 3rd arg = summary only
        fprintf(stderr, "unknown scenario: %s\n", argv[1]);
        return 2;
    }

    // All scenarios, each in a fresh process (light.cpp state is static).
    int failures = 0;
    for (const Scenario& s : SCENARIOS) {
        char cmd[256];
        snprintf(cmd, sizeof cmd, "\"%s\" %s -q", argv[0], s.name);
        FILE* p = popen(cmd, "r");
        char line[256];
        while (fgets(line, sizeof line, p)) fputs(line, stdout);
        if (pclose(p) != 0) failures++;
    }
    return failures ? 1 : 0;
}
