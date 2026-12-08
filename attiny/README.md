# ATtiny85

Code that runs on the ATtiny85 chip, programmed through an Arduino Nano running
ArduinoISP.

## Pinout

Top view, notch / dot at the **pin-1 end** (left side):

```
                +----U----+
   RESET    1 --|         |-- 8    VCC
   PB3 (3)  2 --|         |-- 7    PB2 (2)   SCK
   PB4 (4)  3 --|         |-- 6    PB1 (1)   MISO
   GND      4 --|         |-- 5    PB0 (0)   MOSI
                +---------+
```

Numbers on the **outside** are physical pin numbers (1–8 on the chip).
Numbers in **parentheses** are Arduino code-pin numbers (what you pass to
`pinMode`, `digitalWrite`, `analogWrite`).

| Physical | Code | PWM | ISP role | Used for |
|---:|:---:|:---:|---|---|
| 1 | 5 | — | **RESET** | Don't use as I/O. Held low during programming. |
| 2 | 3 | — | — | RTC SDA, **or** light sensor SIG (ADC3, `A3`) |
| 3 | 4 | ✓ | — | Blue LED (OC1B) |
| 4 | — | — | — | **GND** |
| 5 | 0 | ✓ | **MOSI** | Red LED (OC0A) |
| 6 | 1 | ✓ | **MISO** | Green LED (OC0B) |
| 7 | 2 | — | **SCK** | RTC SCL (free with the light sensor) |
| 8 | — | — | — | **VCC** (2.7–5.5 V) |

The only PWM pins (`analogWrite`) are **0, 1, 4**, and the LED needs all three.
LEDs on the ISP pins flicker during uploads, because avrdude drives those lines.

## Wiring

### Development (Nano attached)

During development everything stays on the breadboard. The Nano programs the
ATtiny and powers it from USB. After an upload ArduinoISP releases its lines,
so the ATtiny runs the new code without unplugging anything.

```
  NANO (ArduinoISP)        ATtiny85
  5V    ──────────────── 8  VCC  ─────────── sensor VCC
  GND   ──────────────── 4  GND  ─────────── sensor GND, LED common leg
  D10   ──────────────── 1  RESET
  D11   ──────────────── 5  PB0  ──[220Ω]─── LED red
  D12   ──────────────── 6  PB1  ──[100Ω]─── LED green
  D13   ──────────────── 7  PB2  ─────────── RTC only: DS3231 SCL   ⚠ unplug during upload
                         2  PB3  ─────────── sensor signal (see below)
                         3  PB4  ──[100Ω]─── LED blue
  RESET ──┤(+)10µF(−)├── GND
```

The sensor must match the build flag (see [Firmware](#firmware)):

| Sensor | Pin 2 (PB3) | Pin 7 (PB2) |
|---|---|---|
| RTC (`USE_RTC`) | DS3231 SDA | DS3231 SCL |
| Light (`USE_LIGHT_SENSOR`) | TEMT6000 SIG, plus 100 kΩ to GND ([why](#parts)) | free |

⚠️ **Check before powering:**
- **VCC/GND reversal** is the #1 ATtiny killer. Pin 8 is VCC, pin 4 is GND,
  diagonally opposite. The notch marks the pin-1 end. Count from the wrong
  end and the chip fries in under a second.
- **5 V only.** Never feed Vin or anything above 5.5 V into pin 8.
- **No battery while the Nano is connected.** Two supplies on VCC fight each
  other. Use either the Nano's 5V or the battery, never both.

The LEDs can stay connected during uploads; they just flicker. With the RTC,
unplug its SCL for each upload (see [Build & upload](#build--upload)). The
light sensor isn't on an ISP pin and can stay connected. For when the 10 µF
cap goes in and comes out, see
[RESET capacitor](../arduino-tools/README.md#reset-capacitor).

### Deployed (battery)

Disconnect the Nano. The battery goes `+` to pin 8 (VCC) and `−`
to pin 4 (GND). The LED and sensor wiring stays the same.

### Parts

**RGB LED:** each color pin goes through a resistor to the LED, and the common
leg goes to GND (the code assumes HIGH = on). Keep each pin at about 20 mA or
less. Red gets **220 Ω** and green/blue get **100 Ω**: red drops only about 2 V,
so it needs the bigger resistor to stay at ~14 mA at 5 V. Green and blue drop
about 3 V and run ~20 mA at 5 V.

**DS3231 RTC (software I²C):** hardware I²C (USI) would put SDA on PB0, which
is the red LED. So `src/rtc.cpp` bit-bangs I²C on PB2/PB3 instead.

| ATtiny pin | DS3231 pin | |
|---|---|---|
| PB3 — physical pin 2 | SDA | I²C data |
| PB2 — physical pin 7 | SCL | I²C clock |
| VCC | VCC | 3.3 V or 5 V |
| GND | GND | |

DS3231 mini boards have built-in 4.7 kΩ pull-ups on SDA/SCL — no external
resistors needed. Coin cell keeps time when the ATtiny is unpowered. The ATtiny
only reads the time. Set it from the Nano (`rtc_reader` in `../arduino-tools/`).

**TEMT6000 light sensor:**

| ATtiny pin | TEMT6000 pin | |
|---|---|---|
| PB3 — physical pin 2 | SIG | analog, 0–1023, higher = brighter |
| VCC | VCC | |
| GND | GND | |

**Pull-down or pull-up.** If the sensor or its SIG wire disconnects, the pin
floats and reads random values. A pull resistor makes it read a steady value
instead. AVR chips have only internal pull-*ups*, so a pull-down has to be an
external resistor:

| | External 100 kΩ pull-down, pin 2 → GND (**recommended**) | Internal pull-up (`-DLIGHT_SENSOR_PULLUP`, test only) |
|---|---|---|
| Disconnected | ~0 ("dark"), so the egg stays on | ~1023 ("day"); the stay-on has to come from software |
| Dark reading | ~0 | offset ~170–340, depending on the chip and temperature (Nano: 265) |
| Effect of light | ×0.91 | ×0.74, on top of the offset |
| Loose contact | glitches read dark, pushing toward on | glitches read day, pushing toward off |
| Current | ~37 µA, daylight only | ~100 µA, always |

The pull-up's offset comes from the divider it forms with the module's 10 kΩ
load. 

## Build & upload

**Prerequisite**: the Nano must already have ArduinoISP flashed onto it.
See [`../arduino-tools/`](../arduino-tools/) (env: `isp_firmware`) for that.

```bash
pio run -e attiny85 -t fuses     # once per new chip: internal 8 MHz, CKDIV8 off, RESET+SPI enabled
pio run -e attiny85 -t upload    # flash the sketch
```

### ⚠️ Disconnect RTC SCL before every upload (RTC build)

**PB2 is both** the I²C `SCL` line AND the ISP programming `SCK` line. The
DS3231's 4.7 kΩ pull-up on SCL loads the SCK signal during ISP, slows the
edges, and causes intermittent `invalid device signature` errors.

Disconnect the DS3231's SCL wire (or just kill the DS3231's VCC, which
disables its pull-ups), and reconnect after the upload. If it still fails,
check the [RESET capacitor](../arduino-tools/README.md#reset-capacitor), reset
the Nano and retry.

### ⚠️ Fuses — don't touch `hfuse` bits 5 or 7

The current fuse values are `lfuse=0xE2 hfuse=0xDF efuse=0xFF` (set in
`platformio.ini` under `board_fuses.*`). Two `hfuse` bits are one-way traps:

- **`RSTDISBL` (bit 7)** — clearing it turns RESET into a GPIO. ISP programming
  needs RESET; you'd need a **high-voltage parallel programmer** to recover.
- **`SPIEN` (bit 5)** — setting it disables SPI programming. Same recovery.

Both are safe in `0xDF`. Never change hfuse without checking these bits stay put.

## Firmware

| File | What |
|---|---|
| `src/main.cpp` | LED pins per chip, HSV→RGB output, `setup()`, `loop()`, quiet window + sleep, startup blink |
| `src/animations.cpp` | hue walk, burst, heartbeat, and their tuning constants |
| `src/rtc.cpp` | bit-banged I²C read of the DS3231 |

**Sensor:** set in `platformio.ini` `build_flags`: `-DUSE_RTC` (DS3231, the
default) or `-DUSE_LIGHT_SENSOR` (TEMT6000 on PB3). Not both, since they share
PB3. With neither, the egg is always on. `-DLIGHT_SENSOR_PULLUP` turns on PB3's
internal pull-up for testing (see [TEMT6000](#parts)); remove it before
deploying.

**Startup:** seed `random()` from the RTC time, then `sanity()` blinks the
configured sensor's status:
- **RTC:** valid read: `(seconds % 10) * 2 + 1` short green blinks.
- **Light sensor:** `1 + reading / 100` short blue blinks, up to 11 in
  daylight. With the pull-down, dark or disconnected reads ≤ 1: 1 blue blink,
  then red. With the pull-up, dark gives about 2–4 and disconnected gives 11.
- **4 long red blinks:** no sensor configured, invalid RTC read, or light
  reading ≤ 1.

**Loop:**
1. **Quiet window:** LEDs are off from 08:10 to 22:00 RTC time. That's
   07:10–21:00 in Spain, because the RTC holds Israel time. If the RTC read is
   invalid (no ACK, garbage, dead coin cell), the egg **stays on**. Lit by day
   is acceptable; dark at night is not. While quiet, the chip sleeps (a few µA)
   and the watchdog wakes it every ~8 s to recheck.
2. **Hue random walk:** steps around the HSV hue wheel toward random targets at
   random speeds. Every 3–24 walks, `WalkBounds` picks new ranges for speed,
   saturation and brightness. It uses HSV because random walks on R/G/B
   separately give muddy colors (`rgbRandomWalk()` is kept, unused).
3. **Gestures:** `burst()` 13% of the time, rapid flashes for up to 3 s.
   `heartbeat()` 21%, a soft red-pink pulse for 5–30 s.

Step delays count loop iterations, not ms. They need `long` because `int` is
16-bit on AVR.

## Simulator (`sim/`)

`sim/main.cpp` compiles the real `src/*.cpp` firmware on your computer, using
Arduino stubs from `sim/Arduino.h` and no RTC. It prints HSV/RGB values as the
colors change. The ATtiny has no serial port, so use the simulator for tuning.

```bash
cd sim && g++ -std=c++17 -O2 -I. main.cpp -o sim && ./sim
```

## ATtiny84

`-e attiny84` builds LEDs only (no sensor flag, so the egg is always on). The pin
map is in `src/main.cpp`. Last known state: red and blue worked, **green
didn't**. It's not recorded whether that was fixed.

## Power

ATtiny85 + RGB LED at full brightness: about 44 h, from 4.17 V to a 3.16 V
cutoff (`../esp32/power-consumption-test.txt`).
