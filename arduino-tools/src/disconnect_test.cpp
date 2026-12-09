#include <Arduino.h>

// What does the light pin read when SIG is disconnected? (attiny task #5)
// TEMT6000 SIG → A5 only (not to the ATtiny). Every second, prints one line
// with four ways of reading the same pin:
//
//   pullup  — pull-up on, average of 96 reads (what the egg measures now)
//   plain   — pull-up off, never driven: average, min, max of 96 reads
//   after-pu — pull-up on, then off; reads right after: does the pin keep
//              the pull-up's charge? first read, average, last, +100 ms later
//   drive-low — pin driven LOW + one read (empties the ADC's sampling
//              capacitor), then released (no pull-up): first, average, last,
//              +100 ms later. Connected → light level; disconnected → ~0?
constexpr uint8_t PIN = A5;
constexpr uint8_t READS = 96;   // ~10 ms, same as the egg

struct Stats { uint16_t first, avg, minR, maxR, last; };

static Stats readMany()
{
    Stats s = {0, 0, 1023, 0, 0};
    uint32_t sum = 0;
    for (uint8_t i = 0; i < READS; i++) {
        uint16_t r = analogRead(PIN);
        if (i == 0) s.first = r;
        sum += r;
        s.minR = min(s.minR, r);
        s.maxR = max(s.maxR, r);
        s.last = r;
    }
    s.avg = sum / READS;
    return s;
}

void setup()
{
    Serial.begin(9600);
    Serial.println("pullup | plain avg min max | after-pu first avg last +100ms | drive-low first avg last +100ms");
}

void loop()
{
    pinMode(PIN, INPUT_PULLUP);
    delay(1);
    Stats pu = readMany();

    pinMode(PIN, INPUT);              // pull-up off, nothing driving the pin
    Stats after = readMany();
    delay(100);
    uint16_t afterLate = analogRead(PIN);

    delay(200);                       // let it drift before the "plain" sample
    Stats plain = readMany();

    pinMode(PIN, OUTPUT);             // drive LOW (PORT bit is 0 after INPUT)
    digitalWrite(PIN, LOW);
    analogRead(PIN);                  // sampling capacitor → 0 V
    pinMode(PIN, INPUT);              // release, no pull-up
    Stats low = readMany();
    delay(100);
    uint16_t lowLate = analogRead(PIN);

    char line[120];
    snprintf(line, sizeof line,
             "%4u | %4u %4u %4u | %4u %4u %4u %4u | %4u %4u %4u %4u",
             pu.avg,
             plain.avg, plain.minR, plain.maxR,
             after.first, after.avg, after.last, afterLate,
             low.first, low.avg, low.last, lowLate);
    Serial.println(line);
    delay(500);
}
