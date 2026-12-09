#pragma once
#include <Arduino.h>

// Day/night decision from light measurements. Pure logic, no hardware.
//
// Feed one measurement every interval; LIGHT_MEASUREMENTS_PER_HOUR of them
// make one "hour". Returns true while it's day (egg dark). Fails on: returns
// false until it has seen enough day/night contrast.
const uint8_t LIGHT_MEASUREMENTS_PER_HOUR = 12;
bool updateDaylight(uint16_t measurement);
