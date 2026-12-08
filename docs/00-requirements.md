# 0. Design requirements

Baseline: [Ski_Guidance_Design_Brief.pdf](../Ski_Guidance_Design_Brief.pdf), draft v0.1 (2026-11-15).
This file records requirements decided after the brief. Where the two differ, this file wins.

## Guide-unit inputs (decided 2026-12-02)

| ID | Requirement |
|---|---|
| HW-1 | **Joystick: M5StickC JoyStick Hat (U073)** on the StickS3 Hat2-Bus. STM32F030 at I2C 0x38, SDA G8, SCL G0, powered from the Hat's 3.3 V pin. Replaces the brief's Chain Joystick (U205) and the interim Unit Joystick2 (U024-V2). |
| HW-2 | **Speed buttons: Unit Dual Button (U025)** on the Grove port. Red button on G9 (yellow wire) = slow down, blue button on G10 (white wire) = speed up (Plan 1). Plain switches, active low. Replaces the Chain Key (U206), so the guide unit has no M5 Chain bus. Until 2026-12-08 the red button was the stop button. |

One StickS3 drives both at once (checked 2026-12-02 against the docs, both schematics and M5's
own code):

- **Pins:** no overlap. The hat uses I2C on G8/G0 (`Wire`, port 0); the buttons use G9/G10 as
  plain inputs. The internal I2C (G47/G48, port 1) is untouched, and M5Unified does not use G0 or
  G8 on the StickS3.
- **Pin mapping:** the StickS3 schematic (Hat2-Bus connector CN2) puts an 8-pin StickC Hat in the
  row GND, EXT_5V, G0 (Boot), G1, G8, BAT, 3V3, 5V_IN. So the hat's SDA (StickC G0) lands on G8 and
  its SCL (StickC G26) on G0. M5's UiFlow2 StickS3 example for a StickC Hat (ToF Hat) uses the same
  pins, SCL G0 and SDA G8.
- **Power:** the hat runs from the 3.3 V pin (3V3_L2, on whenever the ESP32 runs). The Dual Button
  needs the Grove 5 V (`M5.Power.setExtOutput(true)`) and draws about 0.3 mA through its dividers.
- **Mechanics:** the StickS3 docs name three Hats that do not fit (Mini JoyC, Mini EncoderC,
  18650C). The JoyStick Hat is not among them.

> **Gotchas.**
> - **G0 is the ESP32-S3 boot strap pin**, and it is shared with the power chip's BOOT_OUT_OD line.
>   Anything that holds SCL low through a reset starts the StickS3 in download mode.
> - **Fit the hat only while the StickS3 is off.** Seated one pin off, it would put BAT or 5 V on
>   the hat's 3.3 V pin.
> - **The Dual Button is a divider, not a pull-up:** 10 kΩ from the Grove 5 V, 20 kΩ to GND, 100 nF
>   to GND (schematic v1.1). Released reads ≈ 3.3 V, safe for the ESP32-S3; pressed reads 0 V. With
>   the Grove 5 V off, both buttons read pressed. The tests read the lines with pull-downs, so an
>   unplugged cable also reads pressed. The field firmware tells the two apart and ignores both
>   buttons while either line is open (Plan 1, faults).
> - **Not published:** the docs name neither the hat's stick technology (the brief chose a
>   Hall-effect stick against wear) nor an operating-temperature range for either part. The
>   brief's freezer test covers both.

## Plan 1: input-to-vibration mapping (decided 2026-12-08)

Arun's preferred layout from the 2026-12-04 call ([03-meeting-notes.md](03-meeting-notes.md)), in
the detail Bingjian set on 2026-12-08. Firmware: [firmware/guide](../firmware/guide/guide.ino) and
[firmware/skier](../firmware/skier/skier.ino). Every number below is a named constant at the top of
one of those two sketches.

![Plan 1 state machine](../media/20261208_plan1_ski_state_machine.png)

### Hardware

| Skier site | VibraForge address | Sub-chain (XIAO pin) |
|---|---|---|
| Left arm | 0 | D0 (GPIO1) |
| Left chest | 16 | D1 (GPIO2) |
| Right arm | 32 | D2 (GPIO3) |
| Right chest | 48 | D3 (GPIO4) |

VibraForge address = sub-chain × 16 + position: each unit is the first on its own sub-chain. All
units run at 170 Hz. Intensities below are the unit's duty, 0–15.

Guide inputs: StickS3 buttons A and B, the JoyStick Hat (four directions and press), and the Dual
Button (red and blue).

### Mapping

| Guide input | Skier output | How long |
|---|---|---|
| Stick left | Left chest, 7 | While held |
| Stick right | Right chest, 7 | While held |
| Blue button | Left arm, 3 (speed up) | While held |
| Red button | Left arm, 12 (slow down). Wins over blue: with both held the skier gets slow down, never a speed-up | While held |
| Stick down | Slow stop: right arm, 12, 4 Hz square wave (125 ms on, 125 ms off) | 5 s per tilt; tilting again restarts it |
| Stick up, or button A | Emergency alarm: all four units, 15 | 5 s, then silent but latched until a reset |
| Link lost, seen by either unit | The same emergency alarm | 5 s, then silent but latched until a reset |
| Stick pressed for 1 s, while latched | Reset, then all clear: both chest units, 7, double tap (150 ms on, off, on) | 450 ms |
| Button B | Reserved for mode cycling; does nothing yet | |

Direction, speed and slow stop use different units, so they can run at the same time. The all
clear takes both chest units for its 450 ms.

### Stick zones

| Zone | Starts at | Ends below |
|---|---|---|
| Left, right | 50 % | 35 % |
| Down (slow stop) | 50 % | 35 % |
| Up (emergency) | 80 % | 65 % |

Percentages are of full deflection after the 15 % dead zone. The larger axis decides, so a diagonal
counts as its stronger direction; a hard left push that couples some up into the reading (t02) stays
left. Stick down and stick up act when the stick enters the zone; holding it there does nothing
more. Tilt is ignored while the stick is pressed, because pressing it tends to tilt it.

### Emergency rules

- **While latched,** direction, speed and slow stop are ignored, and a running slow stop ends.
- **Stick up or button A while latched** restarts the 5 s alarm. Another link loss does not.
- **A reset during the alarm** ends it at once.
- **A reset is refused** (STOP-7) while the link is down or button A is held.
- **Guide reboot:** the guide forgets its latch, but the skier saw the link drop and latched. Once
  the link is back the guide follows the skier's latch, so a reset is still needed.
- **Skier reboot:** the guide saw the link drop and latched. Once the link is back the skier sees
  that latch and alarms.

### Faults

| Fault | Behaviour |
|---|---|
| Dual Button unplugged | An open line reads as pressed, which would mean nonstop "slow down", so both buttons are ignored while either line is open. Input-fault flag set; guide fault beep. |
| JoyStick Hat not answering | Stick ignored (no direction, no slow stop). Input-fault flag set; guide fault beep. Button A still stops, but a reset needs the stick. |
| JoyStick Hat reading wraps | Held at full deflection, the hat now and then reports a value just past the end wrapped to the far side (full down read as +97…+117 for one or two reads), which latched false emergencies. The driver puts such a jump back on the rail it came from, for at most 20 ms ([joystick_hat.h](../libraries/GuideInputs/src/joystick_hat.h)); the guide's `STATS` line counts them. Found 2026-12-08. |
| Vibration unit or cable dead | Not detectable: the sub-chains only transmit. At boot the skier pulses each unit in turn (left arm, left chest, right arm, right chest); check it before each run. |

### Guide sounds

The case hides the display, so every event has a sound. The display stays for the bench: link,
round-trip time, RSSI, the cue in progress and faults.

| Event | Sound |
|---|---|
| Emergency latched (stick, button A, or following the skier) | 2 kHz, 80 ms |
| Reset | 1.2 kHz, 80 ms |
| Reset refused | 300 Hz, 300 ms |
| Link lost | 880 Hz, 150 ms, every 0.5 s |
| Link back | 2.5 kHz, 60 ms |
| Input fault | 440 Hz, 100 ms, every 2 s |

### Protocol

The guide sends a `CommandFrame` (16 bytes, `kMsgCommand`, [ski_protocol.h](../libraries/SkiLink/src/ski_protocol.h))
every 20 ms, and at once on an emergency or a reset. It carries the latch flag, direction and speed
as levels, and three counters (emergency, slow stop, reset) that go up by one per event. The skier
starts a pattern when a counter changes and times it itself, so a lost frame neither cuts a pattern
short nor plays it twice. Whenever its link comes up, the skier takes the counters as they are: it
is latched during any outage anyway, and a rebooted guide restarts its counters at 0.

The skier answers with the existing `StatusFrame` at 5 Hz. Its `kStatusLatched` flag lets the guide
follow a latch that only the skier saw; the guide ignores that flag for 1 s after a reset, because
older status frames may still carry it. The bench tests t04–t06 keep using `StateFrame`.

### Not yet

- **Mode cycling on button B:** cycle through preset mappings (Plan 1, Plan 2, the fallback) on a
  button that is reachable only with the case open. Rahil's field-tweak interface plugs in here.
- **Button A in the case:** Jen's case covers A, which is now the backup stop. It needs an opening
  or a plunger.

## Stop (decided 2026-11-25, revised 2026-12-08 for Plan 1)

| ID | Requirement |
|---|---|
| STOP-1 | **Instant.** The moment an emergency input fires (stick up past 80 %, or button A), STOP latches and a frame with the latch goes out at once, without waiting for the next 20 ms tick. |
| STOP-2 | **Latched.** Releasing the input does not clear STOP. Every frame keeps the latch flag set until STOP is cleared. |
| STOP-3 | **Cleared only by holding the stick press for 1 s.** The skier's all-clear double tap follows the clear. Revised 2026-12-08: was a click on button A, which Jen's case covers. |
| STOP-4 | **Latency:** input to frame on air ≤ 15 ms worst case. End to end, it must stay under the 45 ms perceptibility threshold (brief 2.2). |
| STOP-5 | **Detection:** the stick is read every 5 ms (200 Hz) and button A on every loop pass. The display is pushed in four strips, so no draw blocks the loop for long; the guide prints the slowest loop pass every 10 s (`STATS`). Revised 2026-12-08: was an edge interrupt on the red button. |
| STOP-6 | **Backup stop on button A** (front, KEY1, G11), for when the stick fails. The frame also carries `kCmdBackupStop`. Revised 2026-12-08: was button B, which is now reserved for mode cycling. |
| STOP-7 | **A clear is refused** while button A is held or the link is down: STOP stays latched and the guide buzzes low. Stick tilt is ignored while the stick is pressed, so the stick cannot hold a stop during its own clear. |
| STOP-8 | **Link loss latches STOP on both units.** The skier alarms on its own, the guide latches too, and each follows the other's latch, so even a one-way dropout ends in a latch that needs the guide's reset. Added 2026-12-08. |

Status: implemented in `firmware/guide` and `firmware/skier` on 2026-12-08; bench check pending
([02-tests.md](02-tests.md)). The t06 demo keeps the old behaviour: red button stops, hold A to clear.

History: the stop input was the Chain Key until 2026-12-02 (polled over the Chain bus), then the
Dual Button's red button until 2026-12-08 (edge interrupt). The reasoning for both is in this
file's git history.

### Changes from the brief

- Brief 3.2 says STOP "fires … continuously until released. A distinct 'all clear' pulse follows
  release." Now the alarm runs for 5 s, STOP stays latched until the guide resets it, and the all
  clear follows the reset.
- Brief 2.1 says "Stop is latched … until the guide releases it". Now: until the guide holds the
  stick press for 1 s.
- Brief section 1 and Figure 1 put the joystick and a stop key on one Chain bus, with the built-in
  button as the backup stop. Now the stick itself sends the stop (up), button A is the backup, and
  the Dual Button carries speed (HW-1, HW-2, Plan 1).

### Open questions, decided 2026-12-08

Q1 and Q2 became STOP-6 and STOP-7 on 2026-11-30. The rest were decided with Plan 1:

| # | Question | Decision |
|---|---|---|
| Q3 | Should a latched STOP survive a guide-unit reset? | The guide forgets it, but the skier saw the link drop and latched, and the guide follows that latch (STOP-8). |
| Q4 | What should the skier feel during a long latched STOP? | 5 s alarm on all units, then nothing until the reset; the all clear follows the reset. |
| Q5 | What does the Dual Button's blue button do? | Speed up (Plan 1). |
| Q6 | An unplugged Dual Button reads as pressed. | It no longer carries the stop. The guide detects the open line, ignores both buttons, sets the input-fault flag and beeps. |

## Radio and antennas (decided 2026-11-30 and 2026-12-02)

| ID | Requirement |
|---|---|
| RF-1 | **Antennas sit outside the clothing layers** on both units, skier and guide: high on the body (shoulder, upper back, helmet), not pressed against skin or under the jacket. The electronics and battery can stay inside for warmth. |
| RF-2 | **The skier unit's controller is a Seeed XIAO ESP32S3 with its external U.FL antenna**, replacing the Adafruit QT Py ESP32-S3 with its on-board antenna. Decided 2026-12-02. |

RF-2 evidence (t04b, same StickS3 guide, same spots):

| Where | QT Py ESP32-S3 (on-board antenna) | XIAO ESP32S3 (U.FL antenna) |
|---|---|---|
| Open field | link to ~30 m only | still linked at 100 m, RSSI −70 dBm (~20 dB above the floor) |
| Concrete corridor, 70 m (its end) | RSSI −80 dBm | RSSI −72 dBm |

The ~20 dB margin at 100 m is what absorbs a body in the path (10–30 dB). Consequences: the
VibraForge firmware's pin definitions must be ported to the XIAO (it uses the XIAO footprint, but
the GPIO numbers differ from the QT Py's), and the antenna needs a mount outside the clothing
(RF-1). Still to measure: the under-jacket test in [TODO.md](../TODO.md).

> **Gotcha: the body is the biggest loss in the link.** At 2.4 GHz a human body between or
> against the antennas costs roughly 10–30 dB, more than any antenna upgrade gains. t04 measured
> RSSI falling to about −90 dBm, the receiver floor, at ~20 m indoors and ~30 m outdoors, and that
> was without bodies in the path. So placement has to be designed in, not left to whoever dresses
> the skier.
>
> This conflicts with the brief's section 1, which keeps the StickS3 inside clothing because of
> its 0–40 °C rating. A board with only an internal antenna (StickS3, AtomS3R, QT Py) cannot have
> both a warm inside position and an outside antenna. That needs a board with an antenna socket
> (e.g. XIAO ESP32S3 with U.FL) and a short cable to the outside.
