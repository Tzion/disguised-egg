// Host-side stand-in for <Arduino.h>, so ../src/*.cpp compiles unmodified.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <thread>

constexpr int OUTPUT = 1;
constexpr int LOW = 0;
constexpr int HIGH = 1;
constexpr uint8_t A3 = 3;

void onPinWrite(uint8_t pin, int val);   // defined in main.cpp (logging)

inline void pinMode(int, int) {}
inline void analogWrite(uint8_t pin, int val)  { onPinWrite(pin, val); }
inline void digitalWrite(uint8_t pin, int val) { onPinWrite(pin, val ? 255 : 0); }

inline long random(long max)           { return std::rand() % max; }
inline long random(long min, long max) { return min + std::rand() % (max - min); }
inline void randomSeed(unsigned long s) { std::srand(s); }
using std::min;
using std::max;

inline void delay(unsigned long ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}
