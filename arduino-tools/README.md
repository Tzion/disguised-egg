# Arduino tools (Nano sketches)

Sketches that get flashed directly onto the **Arduino Nano** over its USB cable.
Each `[env:...]` in `platformio.ini` is a different role the Nano can play —
flash whichever one you need at the moment.

| Env | Purpose | Flash to Nano when… |
|---|---|---|
| `isp_firmware` | ArduinoISP — turns the Nano into an in-circuit programmer for AVR chips (e.g. ATtiny85) | …you want to upload code to an ATtiny |
| `rtc_reader`   | Reads time from a DS3231 over I²C and prints it on Serial | …you want to verify the RTC is keeping time |

```bash
pio run -e <env> -t upload          # flash that role onto the Nano
pio device monitor -b 9600          # for rtc_reader only — view the time stream
```

## Nano as ISP

The Nano-to-ATtiny wiring, and the safety checks before powering, are in
[`../attiny/README.md` → Development](../attiny/README.md#development-nano-attached).

### RESET capacitor

A 10 µF capacitor between Nano RESET and GND.

Required when the Nano is being used as ISP; **must be removed** when you flash
a new sketch onto the Nano itself.

| You're doing… | Cap state | Why |
|---|---|---|
| `pio run -e isp_firmware -t upload` (flashing the Nano) | **REMOVED** | The cap blocks the auto-reset the bootloader needs |
| `pio run -e attiny85 -t upload` (flashing the ATtiny, from `../attiny/`) | **INSTALLED** | The cap stops the Nano from resetting itself when avrdude opens the port |
| `pio run -e rtc_reader -t upload` (flashing the Nano) | **REMOVED** | Same reason as the first row |

Long leg (+) of the cap goes to RESET, short leg (–) to GND.

## Wiring (DS3231 mini) — to Nano

For `rtc_reader`:

| Nano | DS3231 mini | |
|---|---|---|
| 5V  | VCC | |
| GND | GND | |
| A4  | SDA | I²C data |
| A5  | SCL | I²C clock |
