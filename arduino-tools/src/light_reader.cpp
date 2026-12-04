#include <Arduino.h>

// TEMT6000 module: VCC to 5V, GND to GND, SIG to A0.
constexpr uint8_t LIGHT_SENSOR_PIN = A0;
constexpr unsigned long SAMPLE_INTERVAL_MS = 250;

void setup() {
    Serial.begin(9600);
}

void loop() {
    Serial.println(analogRead(LIGHT_SENSOR_PIN));
    delay(SAMPLE_INTERVAL_MS);
}
