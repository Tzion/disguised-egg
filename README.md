# Costume Egg

An LED art piece: an egg lit from inside by RGB light that drifts slowly
through colors at random, with occasional short "gestures" (a burst or a
heartbeat).

| Version | Controller | LEDs | Status |
|---|---|---|---|
| v1 | ESP32 (Lolin S2 Mini; ESP32-C3 Super Mini also supported) | WS2812B strip (6 LEDs) via FastLED | Used at Euphoria 25 (see `media/`) |
| v2 | ATtiny85 + DS3231 RTC | One RGB LED on 3 PWM pins | Current work, deployed in Spain |

## Repo layout

There is one PlatformIO project per device. Open `costume-egg.code-workspace` in
VS Code to load all three.

| Folder | What | Docs |
|---|---|---|
| `esp32/` | v1 firmware | — |
| `attiny/` | v2 firmware (ATtiny85 / ATtiny84) and a host simulator | [`attiny/README.md`](attiny/README.md) |
| `arduino-tools/` | Nano sketches: ISP programmer for the ATtiny, RTC reader | [`arduino-tools/README.md`](arduino-tools/README.md) |
| `media/` | Photos, clips and music from the 2025 event | — |

Branches: `main` is the ESP32 line, with `more_effects` and `color-drift`
experiments. `attiny85` is the v2 work.
