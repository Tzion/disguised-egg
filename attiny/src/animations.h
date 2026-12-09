#pragma once
#include <Arduino.h>

// LED pins and output — defined in main.cpp
extern const uint8_t RED_PIN, GREEN_PIN, BLUE_PIN;
void writeRgb(uint8_t r, uint8_t g, uint8_t b);
void showHsv(uint8_t h, uint8_t s, uint8_t v);

// Runs walks until the current WalkBounds is used up.
// stop() is checked after each walk; returns early if it's true.
void hueRandomWalk(bool (*stop)());

void burst();
void heartbeat();
void blink();
