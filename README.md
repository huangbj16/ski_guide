# Haptic ski guidance system

A guide steers a deaf-blind skier with a joystick and two buttons. The guide's M5StickS3 sends each
command over ESP-NOW to the skier's VibraForge control unit, which drives four vibration units on
the skier's arms and chest.

![Plan 1 prototype: the skier unit with its four vibration units (top) and the guide unit (bottom)](media/20261208_plan%231_prototype.jpg)

[Walkthrough video](media/20261208_plan%231_walkthrough.mp4)

## What you need

| Unit | Parts |
|---|---|
| Guide | M5StickS3, M5StickC JoyStick Hat (U073), Unit Dual Button (U025) with its Grove cable |
| Skier | VibraForge control unit with a Seeed XIAO ESP32S3 and its U.FL antenna, four VibraForge vibration units with cables, a USB-C power bank |
| Setup | A Linux computer with `git` and `make`, a USB-C data cable |

## Setup

### 1. Install the tools (once per computer)

```bash
curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | BINDIR=$HOME/.local/bin sh
```

```bash
arduino-cli config init
```

```bash
arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

```bash
arduino-cli core update-index
```

```bash
arduino-cli core install m5stack:esp32@3.3.10 esp32:esp32@3.2.1
```

```bash
arduino-cli lib install "M5Unified@0.3.0" "M5GFX@0.3.0" "EspSoftwareSerial@8.1.0"
```

```bash
sudo usermod -aG dialout $USER
```

Then log out and back in, so `arduino-cli` is on your `PATH` and the serial ports open without
`sudo`. If `config init` says the file already exists, skip it.

### 2. Get the code

```bash
git clone https://github.com/huangbj16/ski_guide.git
```

```bash
cd ski_guide
```

```bash
cp libraries/SkiLink/src/ski_pairing.example.h libraries/SkiLink/src/ski_pairing.h
```

`ski_pairing.h` will hold your two units' MAC addresses. It stays out of git.

### 3. Assemble

**Guide**

1. Switch the StickS3 off (double-click its power button). Fit the JoyStick Hat on its Hat2-Bus,
   joystick on the same side as the screen (photo above): the hat's 8 pins go into the row that
   runs from GND to 5V_IN, and the other row stays empty. Check that no pin sits outside the header
   before you switch on; a hat seated one pin off puts 5 V on its 3.3 V pin.
2. Plug the Dual Button into the StickS3's Grove port.

**Skier**

1. Seat the XIAO in the control unit and click the antenna onto the XIAO's U.FL connector.
2. Plug one vibration unit into each port, as the only (first) unit on that port:

| Control unit port | XIAO pin | Vibration unit |
|---|---|---|
| CHAIN#1 | D0 | Left arm |
| CHAIN#2 | D1 | Left chest |
| CHAIN#3 | D2 | Right arm |
| CHAIN#4 | D3 | Right chest |

### 4. Flash both units and read their MAC addresses

Connect one board at a time, so it is always `/dev/ttyACM0`.

1. Connect the StickS3. The first upload to a new StickS3 needs download mode: hold its power
   button about 2 s, until the green LED blinks. Then:

   ```bash
   make flash T=guide
   ```

   It builds, uploads and opens the serial monitor. Every 5 s it prints a `PAIRING` line,
   `constexpr uint8_t kGuideMac[6] = {…};`. Put that line in place of the `kGuideMac` line in
   `ski_pairing.h`, then press Ctrl-C.

2. Disconnect the StickS3 and connect the XIAO's own USB-C port:

   ```bash
   make flash T=skier
   ```

   Copy its `kSkierMac` line into `ski_pairing.h` the same way.

### 5. Flash both again, now paired

With the XIAO still connected:

```bash
make upload T=skier
```

Then connect the StickS3 instead:

```bash
make upload T=guide
```

The two units now talk only to each other. Repeat steps 4–5 only if you replace a board.

### 6. Check it works

1. Power the skier unit: power bank into the control unit's USB-C port. The four vibration units
   pulse once each, in order: left arm, left chest, right arm, right chest. The XIAO's LED blinks
   while it has no link.
2. Switch the StickS3 on. Within a few seconds it chirps, its top bar turns green with `LINK OK`, and
   the XIAO's LED stays on.
3. Try each control below.

## Controls (Plan 1)

| Guide | Skier feels |
|---|---|
| Stick left or right, held | Left or right chest |
| Blue button, held | Left arm, weak: speed up |
| Red button, held | Left arm, strong: slow down. With both buttons held, slow down wins |
| Stick down | Right arm pulses for 5 s: slow stop |
| Stick pushed up hard, or button A | All four units for 5 s: emergency stop. It stays latched; other controls do nothing |
| Stick pressed in for 1 s | Clears the emergency stop; both chest units tap twice |

Losing the radio link for 0.5 s also sets off the emergency stop, on both units. The guide's screen
is hidden in its case in the field, so every event also has a sound. The full spec, the sounds and
the fault handling are in [docs/00-requirements.md](docs/00-requirements.md) (Plan 1).

## Troubleshooting

| Problem | Fix |
|---|---|
| Upload cannot find or open the port | `make ports` lists the boards; pass `PORT=/dev/ttyACM1` if needed. StickS3: download mode as in step 4. XIAO: hold its B (boot) button while plugging it in. |
| Uploads fail at random | `sudo systemctl stop ModemManager` |
| No `LINK OK` | Both lines in `ski_pairing.h` must be filled in, and both units flashed after that (step 5). Is the antenna on? |
| A vibration unit stays silent at boot | Its cable, or its port: it must be the first unit on its port |
| An emergency stop you did not trigger | The guide's serial monitor (`make monitor`) prints a `TRACE` of the stick for every stick-up emergency; see [docs/02-tests.md](docs/02-tests.md) |

## More

- [docs/00-requirements.md](docs/00-requirements.md): design decisions and the full Plan 1 spec
- [docs/01-setup.md](docs/01-setup.md): toolchain details, the Arduino IDE instead of `make`, M5 gotchas
- [docs/02-tests.md](docs/02-tests.md): bench tests, one function each, and the results log
- [docs/03-meeting-notes.md](docs/03-meeting-notes.md): meeting notes and action items
- [Ski_Guidance_Design_Brief.pdf](Ski_Guidance_Design_Brief.pdf): the original design brief

```
firmware/guide/       guide unit (M5StickS3)
firmware/skier/       skier unit (VibraForge control unit with XIAO ESP32S3)
firmware/tests/       bench tests t01–t06
libraries/SkiLink/    shared radio link: frame format, ESP-NOW wrapper, pairing addresses
libraries/GuideInputs/  JoyStick Hat and Dual Button drivers
Makefile              make compile | upload | monitor | flash | ports  T=<sketch> [PORT=...]
```
