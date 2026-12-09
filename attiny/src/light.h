#pragma once
#include <Arduino.h>

// Day/night decision from light measurements. Pure logic, no hardware.
//
// Feed one measurement every interval; LIGHT_MEASUREMENTS_PER_HOUR of them
// make one "hour". Returns true while it's day (egg dark). Fails on: returns
// false until it has seen enough day/night contrast.
//
// LIGHT_NO_SENSOR = the sensor is disconnected: returns false (egg on) and
// doesn't store it, so a missing sensor can't look like an endless day.
const uint8_t  LIGHT_MEASUREMENTS_PER_HOUR = 12;
const uint16_t LIGHT_NO_SENSOR = 0xFFFF;
bool updateDaylight(uint16_t measurement);
