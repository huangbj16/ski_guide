# 1. Development environment for the Guide Unit (M5StickS3)

Toolchain: **arduino-cli** + the official **M5Stack board package** + **M5Unified**. It is the
same engine as your Arduino IDE 2.3.10, and both read the same cores (`~/.arduino15`) and
libraries (`~/Arduino/libraries`). So anything installed here also shows up in the IDE.
Use the IDE when you want its serial plotter, and the Makefile for repeatable builds.

PlatformIO is not used here. M5's PlatformIO recipe pins `espressif32@6.12.0`, which is Arduino
core 2.x. The StickS3 needs M5Stack board package ≥ 3.2.5, i.e. Arduino-ESP32 3.x.

## Step 0: Read these first (official docs, in this order)

| # | Doc | What to take from it |
|---|-----|----------------------|
| 1 | [StickS3 product page](https://docs.m5stack.com/en/core/StickS3) | PinMap, **EXT_5V_EN** section (the input/output power warning), download mode, 0–40 °C rating |
| 2 | [StickS3 Arduino quick start](https://docs.m5stack.com/en/arduino/m5sticks3/program) and [button example](https://docs.m5stack.com/en/arduino/m5sticks3/button) | Board selection, download mode, minimum versions (board pkg ≥ 3.2.5, M5Unified ≥ 0.2.12, M5GFX ≥ 0.2.18) |
| 3 | [M5Stack board manager guide](https://docs.m5stack.com/en/arduino/arduino_board) | The board-manager URL |
| 4 | [M5Unified README](https://github.com/m5stack/M5Unified), [Button API](https://docs.m5stack.com/en/arduino/m5unified/button_class), [Power API](https://docs.m5stack.com/en/arduino/m5unified/power_class) | The M5 mental model (below) |
| 5 | [StickS3 power chip (M5PM1)](https://docs.m5stack.com/en/arduino/m5sticks3/m5pm1) | Why the Grove 5 V, speaker and backlight are switched by a PMIC, not GPIOs |
| 6 | [JoyStick Hat](https://docs.m5stack.com/en/hat/hat-joystick) and [M5's UiFlow2 driver](https://github.com/m5stack/uiflow-micropython/blob/master/m5stack/libs/hat/joystick.py) | I2C 0x38; registers 0x01 (raw 12-bit), 0x02 (calibrated X/Y and click), 0x03 (calibration); Hat header pin order |
| 7 | [Unit Dual Button](https://docs.m5stack.com/en/unit/Unit_Dual_Button) and [its schematic](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/578/Sch_UNIT_DualButton_v1.1.pdf) | Which wire is which button; the 10 kΩ / 20 kΩ divider from 5 V that makes it safe on 3.3 V GPIO |
| 8 | [StickS3 schematic](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1207/K150_Stick_S3_PRJ_V0.6_20251111_2025_11_17_16_10_24.pdf), sheet 4 (CN2) | Which Hat2-Bus row a StickC Hat lands on, and that its "Boot" pin is G0 |
| 9 | [ESP-NOW API (ESP32-S3)](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_now.html) | Brief ref [1]: peers, channel, send/receive callbacks, ACK semantics |
| 10 | [arduino-cli install](https://arduino.github.io/arduino-cli/latest/installation/) and [getting started](https://arduino.github.io/arduino-cli/latest/getting-started/) | — |

### The M5 mental model, for an Arduino developer

- `M5.begin(cfg)` detects which M5 board it is running on at runtime. It then sets up the display,
  buttons, power chip, speaker, IMU and internal I2C. You do not configure those pins yourself.
- `M5.update()` must run every `loop()`. It samples the buttons, and after that
  `M5.BtnA.wasPressed()`, `.isPressed()`, `.wasReleased()` and similar calls work.
- `M5.Display` is M5GFX, a LovyanGFX-style API. For flicker-free drawing, draw into an
  `M5Canvas` sprite and `pushSprite()` it.
- `M5.Power` talks to the power chip: battery, charging, and **5 V to the Grove/Hat ports**.
- `M5.Speaker.tone(freq, ms)` drives the speaker; `M5.getPin(m5::pin_name_t::port_a_sda)` returns
  the Grove pins of whatever board you are on.

### StickS3 facts these tests rely on (from the docs + M5Unified 0.3.0 source)

| Function | Pin / note |
|---|---|
| Grove port (HY2.0-4P, "PORT.CUSTOM") | black GND, red 5V, **yellow G9**, **white G10**. Variant: `SDA=9`, `SCL=10` |
| Hat2-Bus (2×8) | One row keeps the StickC Hat order: GND, EXT_5V, **G0** (Boot), G1, **G8**, BAT, 3V3, 5V_IN (docs pins 1, 3 … 15). An 8-pin StickC Hat sits there, so I2C Hats get SDA G8, SCL G0. The other row: G5, G4, G6, G7, G43, G44, G2, G3 |
| Buttons | `BtnA` = KEY1 = G11 (front), `BtnB` = KEY2 = G12. The power button belongs to the PMIC (click = on/reset, double-click = off) and cannot be used as an app button |
| Internal I2C | G47/G48 on I2C port 1, owned by M5Unified (PMIC 0x6E, IMU 0x68, codec 0x18). Use `Wire` (port 0) for external devices, **never `Wire1`** |
| Display | ST7789P3, 135×240 |
| Module | ESP32-S3-PICO-1-N8R8: 8 MB flash, 8 MB octal PSRAM |

## Step 1: Linux prerequisites (already OK on this machine)

- You are in the `dialout` group, and the StickS3 shows up as `/dev/ttyACM0`. Right now it reports
  as "StickS3(UiFlow2)", USB 303a:832b. After the first Arduino upload it reports as the chip's own
  USB-Serial/JTAG, 303a:1001.
- If uploads fail at random, Ubuntu's ModemManager may be probing the new ttyACM port:
  `sudo systemctl stop ModemManager` (or `disable --now`).

## Step 2: Install arduino-cli

```bash
curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | BINDIR=$HOME/.local/bin sh
```

```bash
arduino-cli version
```

If `arduino-cli` is not found, open a new terminal; Ubuntu adds `~/.local/bin` to `PATH` at
login once the folder exists.

## Step 3: Add the M5Stack board-manager URL

The CLI keeps its config in `~/.arduino15/arduino-cli.yaml`, the IDE in
`~/.arduinoIDE/arduino-cli.yaml`. Both point at the same data folders, but each needs its own
board-manager URLs. `config init` only creates the file; if it says the file already exists,
skip it.

```bash
arduino-cli config init
```

```bash
arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

```bash
arduino-cli core update-index
```

In the IDE: *File → Preferences → Additional boards manager URLs*, and add the M5Stack URL.

## Step 4: Install the M5Stack board package

```bash
arduino-cli core install m5stack:esp32@3.3.10
```

```bash
arduino-cli board listall StickS3
```

Expect `M5StickS3   m5stack:esp32:m5stack_sticks3`. The package is M5Stack's build of
Arduino-ESP32 3.3.10 (ESP-IDF 5.5) with their boards added. It downloads about 40 MB, plus
toolchains and per-chip libraries, which come to roughly 1–1.5 GB in total. The Espressif package
you already have (`esp32:esp32` 3.2.1) stays installed, and we use it for the skier stub (QT Py ESP32-S3 or XIAO ESP32S3).

The StickS3 board defaults are already right, so leave the Tools menu alone: USB CDC On Boot =
Enabled, USB Mode = Hardware CDC/JTAG, PSRAM = OPI, Partition = 8 MB (3 MB app).

IDE: *Tools → Board → M5Stack → M5StickS3*.

## Step 5: Install the libraries

```bash
arduino-cli lib install "M5Unified@0.3.0" "M5GFX@0.3.0"
```

The skier demo (`t06_poc_skier`) also needs EspSoftwareSerial, which VibraForge's control-unit
firmware uses for its sub-chains (8.1.0 is already installed here):

```bash
arduino-cli lib install "EspSoftwareSerial@8.1.0"
```

- The JoyStick Hat and the Dual Button need no driver library: `libraries/GuideInputs` has a
  small I2C driver for the hat, built from its register map, that reports I2C errors, plus the
  button input with its wiring check. M5Chain, installed earlier for the Chain Key, is no longer
  used.
- The project's own libraries (`libraries/SkiLink`, `libraries/GuideInputs`) stay in the repo.
  The Makefile passes them with `--libraries libraries`. For the IDE, link them in once, from the
  repo root:

```bash
ln -s "$PWD/libraries/SkiLink" "$PWD/libraries/GuideInputs" ~/Arduino/libraries/
```

## Step 6: Compile everything (no board needed)

```bash
make all
```

All test sketches must build. The StickS3 sketches are checked against this package (IDF 5.5), the
skier stub against the Espressif 3.2.1 core (IDF 5.4). The one IDF-version-specific path is the
ESP-NOW send-callback signature in `ski_link.h`, which is guarded with `ESP_IDF_VERSION`.

## Step 7: First flash (t01)

The StickS3 still runs the UiFlow2 factory firmware, which presents its own USB device, so the
first upload needs **download mode**. With USB connected, hold the side power button about 2 s
until the green LED blinks, then release (StickS3 docs).

```bash
make upload T=t01_board_check
```

```bash
make monitor
```

After this, uploads auto-reset through the built-in USB-Serial/JTAG. You only need download mode
again if a sketch crashes before USB comes up. Flashing replaces UiFlow2;
[M5Burner](https://docs.m5stack.com/en/download) can restore it.

Serial is native USB, so anything printed before the monitor opens is lost. The test sketches wait
about 1 s at boot and repeat their key lines.

## Day to day

| Task | Makefile | Arduino IDE |
|---|---|---|
| Build | `make compile T=t02_joystick_hat` | Verify |
| Flash | `make upload T=t02_joystick_hat` | Upload |
| Monitor | `make monitor` (Ctrl-C quits) | Serial Monitor, 115200 |
| Build + flash + monitor | `make flash T=t02_joystick_hat` | — |
| Other port | `make upload T=... PORT=/dev/ttyACM1` | Tools → Port |
| Skier sketches (XIAO by default) | `make upload T=t06_poc_skier PORT=/dev/ttyACM1`; the QT Py with `SKIER_BOARD=qtpy` | Board: esp32 → XIAO_ESP32S3, or Adafruit QT Py ESP32-S3 No PSRAM |

## M5 gotchas collected while setting this up

1. **Grove/Hat 5 V is switched by the power chip.** The StickS3 docs say M5Unified starts with it
   off; the current M5Unified source (0.3.0) turns it on (`cfg.output_power = true`). Every sketch
   here calls `M5.Power.setExtOutput(true)` explicitly. If a unit seems dead, check this first
   (t01 shows it).
2. **Never feed 5 V into the Grove port or Hat EXT_5V while that output is on.** The docs warn
   about a short circuit. Power the StickS3 only through USB-C or Hat 5V_IN.
3. **One Grove port.** It carries the Dual Button (two GPIO inputs). The joystick is a Hat on the
   Hat2-Bus, so the two never compete for pins.
4. Speaker: wait about 1 s after start before the first tone. On battery, keep the volume below
   75 % (the docs warn of resets).
5. Rated 0–40 °C: StickS3. No rating is published for the JoyStick Hat or the Dual Button. The
   freezer test from the brief still applies.
6. **Fit Hats only while the StickS3 is off.** A Hat seated one pin off puts BAT or 5 V on its
   3.3 V pin.
7. **The Hat's SCL is G0, the boot strap pin**, which the power chip can also pull (BOOT_OUT_OD).
   Anything that holds SCL low through a reset starts the StickS3 in download mode.
