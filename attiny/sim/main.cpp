// Native host simulator for the ATtiny RGB drift logic.
//
// Build & run (from this folder):
//     g++ -std=c++17 -O2 -I. main.cpp -o sim && ./sim
//
// Compiles the REAL firmware (../src/*.cpp) against the stubs in
// ./Arduino.h — no copying. Edit the firmware, rebuild, run.
// RTC is stubbed as "no RTC" (NO_RTC), so the quiet window never triggers.

#define __AVR_ATtiny85__   // select the ATtiny85 pin map in main.cpp
#define NO_RTC             // use rtc.cpp's stub readRtc() (returns invalid)

#include <iomanip>
#include <iostream>

#include "../src/rtc.cpp"
#include "../src/animations.cpp"
#include "../src/main.cpp"

// Print one row every N color writes (one write = R, G, B all set).
constexpr long PRINT_EVERY_N = 10;

static uint8_t rgb[3];
static long writes = 0;

void onPinWrite(uint8_t pin, int val)
{
    if (pin == RED_PIN)   rgb[0] = val;
    if (pin == GREEN_PIN) rgb[1] = val;
    if (pin != BLUE_PIN) return;
    rgb[2] = val;   // blue is written last → one full color write

    if (writes++ % PRINT_EVERY_N != 0) return;
    if (writes > 1) std::cout << "       ⋮ (" << (PRINT_EVERY_N - 1) << " writes skipped)\n";
    std::cout << std::setw(6) << writes
              << " | " << std::setw(3) << (int)hue.current
              << " | " << std::setw(3) << (int)hue.saturation
              << " | " << std::setw(3) << (int)hue.value
              << " | " << std::setw(3) << (int)rgb[0]
              << " | " << std::setw(3) << (int)rgb[1]
              << " | " << std::setw(3) << (int)rgb[2]
              << "  | " << std::setw(4) << (int)hue.target
              << " | " << std::setw(5) << hue.stepDelay
              << "\n";
}

int main()
{
    std::cout << std::unitbuf;   // flush every << so prints aren't lost on Ctrl-C
    std::srand(42);              // reproducible — change seed for variety

    std::cout << " write |   H |   S |   V |   R |   G |   B  |  tgt | delay\n";
    std::cout << "-------+-----+-----+-----+-----+-----+------+------+-------\n";

    setup();
    for (;;) {
        loop();
        std::cout << "   ─── new WalkBounds: walks=" << bounds.walksLeft
                  << "  delay=[" << bounds.minDelay << "," << bounds.maxDelay << "]"
                  << "  sat=[" << (int)bounds.minSat << "," << (int)bounds.maxSat << "]"
                  << "  val=[" << (int)bounds.minVal << "," << (int)bounds.maxVal << "]\n";
    }
}
