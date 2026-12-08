# 2. Guide Unit bench tests

Run these in order. Each one checks a single function the Guide Unit needs, and its header comment
repeats the pass criteria. Write results into the log at the bottom; the numbers feed the guide
firmware (stick range, poll times, link figures).

| Test | Board | Wiring | Checks |
|---|---|---|---|
| t01_board_check | StickS3 | nothing, or JoyStick Hat on the Hat2-Bus | toolchain, screen, A/B buttons, speaker, battery, Grove 5 V, Hat I2C scan, MAC |
| t02_joystick_hat | StickS3 | JoyStick Hat → Hat2-Bus | I2C driver, centring, dead zone, direction/level mapping, orientation, I2C fault |
| t03_dual_button | StickS3 | Dual Button → Grove | wiring check, which button is which, bounce and glitches, fail-safe when unplugged or unpowered |
| t04_espnow_guide + t04_espnow_skier_stub | StickS3 + QT Py ESP32-S3 | none | link, ACK rate, delivery, RTT, watchdogs both ways, pairing |
| t05_inputs_combined | StickS3 | JoyStick Hat → Hat2-Bus, Dual Button → Grove | both inputs together, StateFrame contents, tap latching, fault flags, cycle time |
| t06_poc_guide + t06_poc_skier | StickS3 + VibraForge control unit (XIAO ESP32S3) | as t05; three vibration units on sub-chain D0 | proof-of-concept demo: stick and stop button → ESP-NOW → vibration |
| guide + skier (field firmware) | StickS3 + VibraForge control unit (XIAO ESP32S3) | as t05; one vibration unit on each of D0–D3 | Plan 1 end to end: every cue, emergency latch and reset, link loss, faults, loop time |

## Hardware note: guide inputs (HW-1, HW-2)

Since 2026-12-02 the guide unit uses an **M5StickC JoyStick Hat (U073)** and a **Unit Dual Button
(U025)**, instead of the brief's Chain Joystick and Chain Key. Why one StickS3 can drive both is in
[00-requirements.md](00-requirements.md#guide-unit-inputs-decided-2026-12-02). In short:

- **JoyStick Hat → Hat2-Bus.** I2C 0x38, SDA G8, SCL G0, 3.3 V. Its 8 pins go into the Hat2-Bus
  row that starts with GND and ends with 5V_IN, which is docs pins 1, 3, 5 … 15; the other row
  stays empty. **Fit or refit it only while the StickS3 is off** (USB unplugged, power button
  double-clicked). Seated one pin off, it would put BAT or 5 V on the hat's 3.3 V pin. Check by
  eye that no hat pin sits outside the header before powering on. Pulling it off while running is
  fine.
- **Dual Button → Grove,** with a normal Grove cable. Red button on G9 (yellow), blue on G10
  (white). The lines read LOW when pressed, and also when the cable is out or the Grove 5 V is off
  (fail-safe).

The t02/t03 results logged on 2026-11-25 are for the old parts (Unit Joystick2, Chain Key).

---

## t01: board check

```bash
make flash T=t01_board_check
```

**Pass:** the serial report says `M5StickS3`, 8 MB flash, 8 MB PSRAM, Arduino core 3.3.x, and
`Grove 5V out: ON`. A and B light up their boxes and beep. With the JoyStick Hat fitted, **B**
scans the Hat2-Bus I2C (SDA G8, SCL G0) and lists `0x38`.
**Record:** the `kGuideMac` line → `libraries/SkiLink/src/ski_pairing.h`. That file is local
and git-ignored, so MAC addresses never reach GitHub. On a fresh checkout, create it from
`ski_pairing.example.h` (see that file's header).

## t02: JoyStick Hat (Hat2-Bus)

Fit the hat with the StickS3 off (see the hardware note above), then:

```bash
make flash T=t02_joystick_hat
```

Keep your hands off the stick for the first second; that is when it centres. Then:

1. Serial prints `JoyStick Hat found at 0x38 (SDA G8, SCL G0)` and `Centre … accepted`. If the hat
   is not found, switch off and re-seat it.
2. Push full left, right, up and down. The dot should follow. Left/right must give `dir LEFT` /
   `RIGHT`, and pushing up must raise `lvl`. If an axis is mirrored or swapped, set `invertX`,
   `invertY` or `swapAxes`, either in `StickConfig` (`stick_shaper.h`) or in the sketch with
   `StickConfig c; c.invertX = true; StickShaper shaper(c);`. The hat's orientation on the
   StickS3 decides this, so expect at least one flag.
3. Swirl the stick around its full range, then press **A**. Serial prints `RANGE x lo..hi, y lo..hi`
   for the calibrated values (nominal −127…127) and the raw 12-bit counts.
4. Click the stick: the dot turns red and `click YES` shows.
5. Pull the hat off: the screen shows `I2C ERROR` on the next frame. Switch off before refitting.
6. Optional: open the Arduino IDE 2 Serial Plotter on the port; the `name:value` lines plot directly.

**Record:** centre X/Y; min/max per axis, which give the counts from centre to full deflection
(set `StickConfig::fullScale` slightly below the smallest half-range); which orientation flags
were needed; `read` time in µs. If the calibrated range is lopsided or stays well short of ±127,
the hat's own calibration is off. It can be redone through its register 0x03 (hat docs); t02 does
not do that.

## t03: Unit Dual Button (Grove)

Grove cable from the StickS3 Grove port to the Dual Button.

```bash
make flash T=t03_dual_button
```

1. **Wiring check at boot.** Serial prints `Wiring RED  (G9): released (unit present, powered)` and
   the same for BLUE. `OPEN` means nothing is connected. `LOW` means a button is held or the
   Grove 5 V is off. **B** runs the check again.
2. Press each button: its own box fills (red or blue), and Serial prints `RED DOWN` and
   `RED UP after N ms`. If the red button fills the blue box, the unit's wires differ from its
   docs: swap `kBtnRed` and `kBtnBlue` in `guide_pins.h` and note it in the log.
3. Press each button 20 times, mixing fast taps and long holds. `glitches` must stay 0. A glitch
   is a short pulse that puts the line back where it started, which an edge-latched STOP would
   take for a press. `burst max` is the worst bounce per transition; 1 means clean.
4. Pull the cable: within 0.5 s both boxes turn orange with `UNPLUGGED`. Both read as pressed,
   which is the fail-safe. Replug: both `up`.
5. Press **A** to switch the Grove 5 V off: both buttons read `DOWN` (fail-safe). Press **A**
   again to switch it back on.

**Record:** the boot wiring lines; `burst max` and `glitches` after 20 presses each; the shortest
tap (`UP after N ms`); steps 4 and 5 OK.

## t04: ESP-NOW link (StickS3 ↔ skier stub)

The same skier stub builds for two boards (Espressif core, board defaults):

| Board | Make | IDE board | Antenna | Link LED |
|---|---|---|---|---|
| Adafruit QT Py ESP32-S3 (No PSRAM) | `SKIER_BOARD=qtpy` | esp32 → Adafruit QT Py ESP32-S3 No PSRAM | on-board | NeoPixel red = no link, green = link |
| Seeed XIAO ESP32S3 | `SKIER_BOARD=xiao` (default since RF-2) | esp32 → XIAO_ESP32S3 | U.FL external only, **must be attached** (the board has no on-board antenna) | yellow LED blinking = no link, steady = link |

1. Flash the skier stub onto the skier board, which usually appears as `/dev/ttyACM1` when both
   boards are plugged in. Use `make ports` to check. If the upload can't connect: on the QT Py,
   hold BOOT, tap RESET, release BOOT; on the XIAO, hold BOOT while plugging in USB, then release.

```bash
make upload T=t04_espnow_skier_stub SKIER_BOARD=xiao PORT=/dev/ttyACM1
```

2. Open its monitor in a second terminal:

```bash
make monitor PORT=/dev/ttyACM1
```

3. Flash the guide side onto the StickS3:

```bash
make flash T=t04_espnow_guide
```

4. **Bench pairing.** With both MACs still zero in `ski_pairing.h`, the guide broadcasts and the
   two learn each other from their first frames. Both monitors print a ready-to-paste
   `kGuideMac` / `kSkierMac` line. Paste both lines into `ski_pairing.h` and reflash both boards.
   The guide screen should now say `unicast` from boot. That is the brief's fixed pairing, with
   no pairing step.

**Checks, with fixed pairing:**

| # | Action | Expected |
|---|---|---|
| a | Both on, 1 m apart | `LINK OK`, ACK ≈ 100 %, app ≈ 100 %, RTT a few ms; stub `frames/s≈50 gaps=0`, LED green |
| b | Hold StickS3 button A | stub prints `CMD ... STOP`; release prints the next command |
| c | Power off / reset the stub | guide turns red and beeps within 0.5 s (`EVENT link lost`) |
| d | Stub back on | `LINK OK` again with no re-pairing; guide logs `EVENT skier unit rebooted` |
| e | Reset the StickS3 | stub prints `LINK LOST` and turns red within 0.5 s, then `LINK UP` and green when the guide is back |
| f | StickS3 in a closed fist / inside a jacket | watch ACK and RSSI drop: a quick body-blocking preview |

The guide serial output is CSV, one line per second
(`ms,mac_ack_pct,app_delivery_pct,rtt_avg_ms,rtt_max_ms,rssi_dbm,link_up,tx_refused,skier_resets`),
so it can be logged with `make monitor | tee link.csv`.

In broadcast (learning) mode the ACK column always shows 100 %: broadcast frames are never
acknowledged. Read ACK only in unicast. **App delivery** comes from the skier's own frame count,
so it holds in both modes.

### t04b: antenna A/B range walk (QT Py on-board antenna vs. XIAO U.FL antenna)

Goal: see how much the XIAO's external antenna extends range, with identical firmware.

- **Swapping boards:** power only one skier stub at a time. With `kSkierMac` left at zero, the
  StickS3 learns the first stub that answers after it boots, so **reset the StickS3 after every
  swap**. Its screen then says `unicast` again.
- **Same conditions for both runs:** outdoors, line of sight, same route and marked spots (10, 20,
  30 m … until the link drops). Put the stub on a power bank at a fixed height (about 1.2 m, e.g.
  on a post or tripod) with nothing within 10 cm. Stand the XIAO's antenna upright. Hold the
  StickS3 the same way every time, at chest height, arm away from the body.
- **At each spot,** wait about 10 s, then read `RSSI`, `ACK` and `app` from the guide screen.
  The screen's RSSI is measured on frames from the skier; the link is reciprocal, so the skier's
  antenna improves both directions by the same amount.
- **The limit** is where RSSI reaches about −90 dBm and ACK falls below about 90 %.
- **Optional, closer to the real use:** repeat the XIAO run with the stub worn outside a jacket
  on the shoulder (RF-1), to see the body's effect.

| Distance | QT Py RSSI / ACK % | XIAO RSSI / ACK % | XIAO worn RSSI / ACK % |
|---|---|---|---|
| 10 m | | | |
| 20 m | | | |
| 30 m | | | |
| 40 m | | | |
| 50 m | | | |
| 60 m | | | |
| limit | | | |

## t05: both inputs together

Wiring: JoyStick Hat on the Hat2-Bus (fitted while off, as in t02), Dual Button on the Grove port
(as in t03).

```bash
make flash T=t05_inputs_combined
```

Stop behaviour here is still the brief's, not STOP-1..7: STOP lasts while the red button is held,
and StickS3 button **A** is the backup stop.

**Pass:**
- Stick changes show in the frame on screen within one tick.
- Red button → `STOP`, flags `0x01`. A quick tap still shows STOP for at least one frame (Serial
  prints it), because the button interrupt latches it.
- **A** → `STOP (btn A)`, flags `0x03`.
- Blue button → `blue DOWN` on screen and `blue=1` on Serial; the frame does not change (role
  open, Q5).
- Pull the Dual Button cable: `STOP` at once, then within 0.5 s `red UNPLUGGED` and flags `0x05`.
- Pull the hat off: flags gain `0x04` (input fault) and the direction is forced to none.
- The input `cycle` stays well under 20 ms.

**Record:** cycle time typical/max (press **B** to reset max).

## t06: proof-of-concept demo (input → ESP-NOW → vibration)

The first end-to-end run: the guide's stick and stop button drive three vibration units on the
skier side.

**Skier side:** a VibraForge control unit with the XIAO ESP32S3 and its U.FL antenna attached. Three
vibration units hang on sub-chain **D0**, addresses 0, 1, 2 counted from the control unit. To use
another port, change `kChain` in the sketch. Flashing replaces the stock BLE firmware until you
flash that back.

| Guide input | Skier output (all 170 Hz) |
|---|---|
| stick left | unit 0 at intensity 7, while held |
| stick right | unit 1 at intensity 7, while held |
| red button | **STOP**: unit 2 at intensity 15 (full), latched; units 0 and 1 off |
| StickS3 **A** held 1 s | clears STOP; refused while the red button still reads pressed |
| nothing for 0.5 s (link lost) | all units off, XIAO LED blinks |

The up/down axis, the blue button and button B do nothing in this demo.

1. Flash the skier first and watch its boot: units 0, 1, 2 pulse once each, in order (wiring
   check).

```bash
make upload T=t06_poc_skier PORT=/dev/ttyACM1
```

```bash
make monitor PORT=/dev/ttyACM1
```

2. Flash the guide:

```bash
make flash T=t06_poc_guide
```

**Pass:**
- The guide's top bar turns green with `LINK OK`, and the XIAO LED goes steady.
- Left and right each buzz their own unit for as long as the stick is held, and stop at centre.
- A red press starts unit 2 at full strength at once. It keeps running after release, and
  pushing the stick does nothing.
- Holding **A** for 1 s stops it (high beep). Holding **A** while the red button is still down
  gives a low beep and STOP stays.
- Switch the guide off: all units stop within 0.5 s and the XIAO LED blinks. Switch it on: `LINK UP`
  again with no re-pairing.

## Field firmware: Plan 1 bench check

The field firmware, `firmware/guide` and `firmware/skier`, on the bench. The mapping, the stick
zones and every rule checked below are in [00-requirements.md](00-requirements.md#plan-1-input-to-vibration-mapping-decided-2026-12-08).

**Skier side:** the VibraForge control unit with the XIAO ESP32S3 and its U.FL antenna attached. One
vibration unit as the first on each sub-chain: **D0 left arm, D1 left chest, D2 right arm, D3 right
chest**. Flashing replaces the stock BLE firmware until you flash that back. **Guide side:** wired as
in t05.

1. Flash the skier and watch its boot: the four units pulse once each, in the order above (wiring
   check).

```bash
make upload T=skier PORT=/dev/ttyACM1
```

```bash
make monitor PORT=/dev/ttyACM1
```

2. Flash the guide:

```bash
make flash T=guide
```

**Pass:**

- **a. Link:** the guide's top bar turns green with `LINK OK` and chirps; the XIAO LED goes steady.
- **b. Direction:** stick left and right each run their own chest unit while held, and stop at
  centre. A diagonal follows its stronger direction.
- **c. Speed:** blue runs the left arm weakly, red strongly; with both held, red wins.
- **d. Slow stop:** a tilt down pulses the right arm at 4 Hz for 5 s. Holding the stick down does not
  extend it, and a second tilt restarts it. Direction and speed still work meanwhile.
- **e. Emergency:** a hard push up runs all four units at full strength for 5 s, then they stop.
  The guide blips (2 kHz) and its screen turns red with `STOP`. Stick and buttons now do nothing. A
  second push up gives another 5 s.
- **f. Reset:** holding the stick press for 1 s blips (1.2 kHz), both chest units tap twice, and the
  cues work again. A reset during the alarm ends it at once.
- **g. Backup stop:** button **A** gives the same alarm. Holding A while holding the stick press
  gives a low buzz, and STOP stays.
- **h. Link loss:** switch the guide off. Within 0.5 s the skier alarms for 5 s and its LED blinks.
  Switch the guide on: once linked, it shows `STOP` (`skier latched`) and blips; reset as in f.
  Then unplug the skier's power: the guide beeps (880 Hz) every 0.5 s and shows `STOP`, and a reset
  attempt buzzes low. Plug it back in: after its self-test the skier alarms for 5 s; reset.
- **i. Faults:** unplug the Dual Button. Serial says `UNPLUGGED`, no speed cue runs, and the guide
  beeps (440 Hz) every 2 s; plug it back and speed works again. Pull the JoyStick Hat off (refit
  only with the StickS3 off): `Stick FAULT` and the same beep, and button A still stops.
- **j. Loop time:** the serial `STATS loop max` line stays under about 10 ms, so a stick or A input
  is on air within 15 ms (STOP-4).

**Record:** `STATS loop max`; whether 80 % up is easy to reach on purpose and never reached while
steering; whether intensity 3 (speed up) can be felt through a sleeve.

**Stick diagnosis:** every stick-up emergency prints a `TRACE` block on the guide's serial monitor:
the stick from 240 ms before to 80 ms after the trigger, one line per 5 ms sample (`x y` = the hat's
reading, `sx sy` = % after the dead zone, which the zones use). Copy the whole block into the log
for any emergency you did not mean. Typing `s` in the monitor toggles a live `STICK` line at 50 Hz.

---

## Results log

| Date | Test | Result | Numbers / notes |
|---|---|---|---|
| 2026-11-25 | t01 | pass | M5StickS3 (board id 26), ESP32-S3 rev 2, 8 MB flash / 8 MB PSRAM, core 3.3.10, IDF v5.5.4, M5Unified 0.3.0, Grove 5V ON, battery 85 % / 3982 mV. Guide MAC in local `ski_pairing.h` |
| 2026-11-25 | t02 (Unit Joystick2, since replaced) | pass (after `invertY = true`) | rest X 32.1k–33.0k (varies per release), rest Y ~33.45k; range x 61–65466, y 57–65457 → `fullScale = 31000`; read 1261 µs at 100 kHz (2 transactions); full left push couples ~-4.3k counts into Y. Click and unplug/replug recovery OK |
| 2026-11-25 | t03 (Chain Key, since replaced) | pass | probe: key TX = white (G10), edges yellow 0 / white 25, config confirmed; 1 device, Chain Key ID 1, fw 1; taps 51–121 ms detected, hold 781 ms; poll avg 3047 µs, max 3405 µs; button A backup and unplug/replug recovery OK |
| 2026-11-30 | t04 | pass | checks a–f pass with the QT Py ESP32-S3 stub; NeoPixel red/green follows the link. Close range: ACK 100 %, app 100 %, RSSI −47 dBm, RTT 3.2 ms avg / 5 ms max; link lost at RSSI −93 dBm ([LINK OK](../media/20261130_LINK_OK.jpg), [LINK LOST](<../media/20261130_LINK LOST.jpg>), videos: [indoor](../media/20261130_INDOOR_TEST.mp4), [outdoor](../media/20261130_OUTDOOR_TEST.mp4)). Range limited by signal strength: RSSI falls to about −90 dBm (receiver floor) at ~20 m indoors and ~30 m outdoors, i.e. no margin at the 30 m target. Both boards have internal antennas only. Next: skier stub on a XIAO ESP32S3 with its U.FL antenna, then re-measure at the same spots |
| 2026-12-02 | t04b | XIAO +8 dB | Wide outdoor concrete corridor, 70 m long: **both** the QT Py (on-board antenna) and the XIAO ESP32S3 (U.FL antenna) still linked at its far end, vs. ~30 m for the QT Py in open space the day before, so the walls' reflections explain the longer reach. RSSI at 70 m: XIAO −72 dBm, QT Py −80 dBm, so the external antenna is worth about 8 dB (single readings; expect a few dB of scatter). RTT varied 4–80 ms near the far end; link stayed up. Still to do: open-field RSSI at the same spots, worn under a jacket, body in path |
| 2026-12-02 | t04b open field | XIAO ≫ QT Py | Open space: QT Py (on-board antenna) linked to ~30 m only; XIAO ESP32S3 (U.FL antenna) still linked at 100 m with RSSI −70 dBm, i.e. ~20 dB above the receiver floor. The gap is far larger than the ~8 dB seen in the corridor, probably because the QT Py's small on-board antenna has orientation-dependent weak spots that the corridor's reflections filled in. Media: [stub on the post](../media/20261203_100m_comm_test.jpg), videos [1](../media/20261203_100m_comm_test.mp4), [2](../media/20261203_100m_comm_test2.mp4). Next: under-jacket test |
| 2026-12-02 | t02 (JoyStick Hat) | pass | Found at 0x38 (SDA G8, SCL G0); boot centre 0.0, 0.0 accepted. No orientation flag needed. Calibrated range: x −127…+127 and y −127 (down) clip at the hat's limit; up reaches only +107/+108 (with x +24 at the same time). Raw 12-bit: x 393–3929, y 55–4015, rest ~2012/1970. The raw axes sit at 45° to the calibrated ones (left = raw x and y both up), so the hat rotates them in firmware. After a release the stick rests at (0, 0) or up to (+11, −8), i.e. ~130 raw counts of drift → `fullScale = 100` (up range minus drift), `deadZone` 0.12 → 0.15. A hard left push also gave y +31…+51, briefly level 1: cross-coupling to handle when the joystick mapping is decided. Read 712–717 µs (one 3-byte transaction, 100 kHz). Click and hat removal OK (reported) |
| 2026-12-02 | t03 (Dual Button) | pass | All steps reported working (wiring check, red/blue mapping, presses, unplugged and Grove 5 V off read as pressed). Burst/glitch counts and tap lengths not recorded |
| 2026-12-02 | t05 | pass | Both inputs into the StateFrame reported working. Cycle time not recorded |
| 2026-12-08 | field firmware (Plan 1), partial | false emergency found, fixed | Repeated stick-down pushes sometimes latched `EMERGENCY (stick up)`. Three `TRACE`s: stick held at full down (y −127, x steady at 20–40), then y read +117, +115 +115, and +97 for one or two 5 ms reads and −127 again. Not a movement (a release takes ~15 ms just to reach centre): the hat's int8 output wrapping past −127 (−139…−159). Fixed in `JoystickHat::read()`, which puts such jumps back on the rail; `STATS` now counts them. Reset, slow stop and the emergency latch behaved as specified. `STATS loop max` 9.1–11.7 ms, above the ~10 ms mark in check j (STOP-4): to look into. Other checks not reported yet |
