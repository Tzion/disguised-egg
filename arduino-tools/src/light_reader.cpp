#include <Arduino.h>

// Two TEMT6000 modules: VCC to 5V, GND to GND, SIG to A5 / A4.
// Reading is 0–1023: higher = brighter.
constexpr unsigned long PRINT_INTERVAL_MS = 800;

// Read continuously and print the average every interval.
// Averaging hides the 100 Hz flicker of LED lights; min/max reveal it.
struct Sensor {
    const char* name;
    uint8_t pin;
    uint32_t sum;
    uint16_t minRead;
    uint16_t maxRead;
};

Sensor sensors[] = {{"A5", A5, 0, 1023, 0}, {"A4+pullup", A4, 0, 1023, 0}};
uint16_t count = 0;
unsigned long lastPrint = 0;

void setup() {
    Serial.begin(9600);
    pinMode(A4, INPUT_PULLUP);   // test: internal pull-up on A4 only; A5 stays plain
}

void loop() {
    for (Sensor& s : sensors) {
        uint16_t reading = analogRead(s.pin);
        s.sum += reading;
        if (reading < s.minRead) s.minRead = reading;
        if (reading > s.maxRead) s.maxRead = reading;
    }
    count++;

    if (millis() - lastPrint >= PRINT_INTERVAL_MS) {
        for (Sensor& s : sensors) {
            Serial.print(s.name);
            Serial.print(" avg ");  Serial.print(s.sum / count);
            Serial.print(" min ");  Serial.print(s.minRead);
            Serial.print(" max ");  Serial.print(s.maxRead);
            Serial.print("   |   ");

            s.sum = 0;
            s.minRead = 1023;
            s.maxRead = 0;
        }
        Serial.print("n ");  Serial.println(count);

        count = 0;
        lastPrint = millis();
    }
}
