# 0. Design requirements

Baseline: [Ski_Guidance_Design_Brief.pdf](../Ski_Guidance_Design_Brief.pdf), draft v0.1 (2026-11-15).
This file records requirements decided after the brief. Where the two differ, this file wins.

## Guide-unit inputs (decided 2026-12-02)

| ID | Requirement |
|---|---|
| HW-1 | **Joystick: M5StickC JoyStick Hat (U073)** on the StickS3 Hat2-Bus. STM32F030 at I2C 0x38, SDA G8, SCL G0, powered from the Hat's 3.3 V pin. Replaces the brief's Chain Joystick (U205) and the interim Unit Joystick2 (U024-V2). |
| HW-2 | **Stop button: red button of the Unit Dual Button (U025)** on the Grove port, G9 (yellow wire). The blue button is on G10 (white wire); its role is open (Q5). Plain switches, active low. Replaces the Chain Key (U206), so the guide unit has no M5 Chain bus. |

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
>   unplugged cable also reads pressed (Q6).
> - **Not published:** the docs name neither the hat's stick technology (the brief chose a
>   Hall-effect stick against wear) nor an operating-temperature range for either part. The
>   brief's freezer test covers both.

## Stop (decided 2026-11-25 and 2026-11-30)

| ID | Requirement |
|---|---|
| STOP-1 | **Instant.** The moment the red button is pressed, STOP latches and a StateFrame with the stop flag goes out at once, without waiting for the next 20 ms tick. |
| STOP-2 | **Latched.** Releasing the red button does not clear STOP. Every StateFrame keeps the stop flag set until STOP is cleared. |
| STOP-3 | **Cleared only by a click on the StickS3 button A** (front, KEY1, G11). The skier's "all clear" pulse follows the clear, not the button release. |
| STOP-4 | **Latency:** button press to StateFrame on air ≤ 15 ms worst case. End to end, it must stay under the 45 ms perceptibility threshold (brief 2.2). |
| STOP-5 | **Detection by an edge interrupt** on the red button's line, which starts the send at once (STOP-1) and also catches a tap that ends before the next frame; the line level is read at every frame as well. Revised 2026-12-02 for the Dual Button; it was polling over the Chain bus (see below). |
| STOP-6 | **Backup stop on button B** (side, KEY2, G12), for when the stop button fails. Pressing it latches STOP exactly like the red button, and the frame also carries `kStateBackupStop`. Decided 2026-11-30 (was Q1). |
| STOP-7 | **A clear is ignored while a stop input is still held** (red button or button B): STOP stays latched. Decided 2026-11-30 (was Q2). |

Status: decided, **not implemented yet**. The bench tests (t04, t05) still use the brief's
behaviour: STOP lasts while held, and button A is the backup stop.

### Why an interrupt plus a level read

- The red button is a plain switch on a GPIO, so a press reaches the ESP32 directly and an edge
  interrupt fires within microseconds. STOP-4 then depends only on the send path.
- The level read at every frame covers anything the interrupt could miss, such as a press that
  began before boot or during a wiring check.
- The unit's RC network (≈ 6.7 kΩ × 100 nF ≈ 0.7 ms) debounces in hardware. t03 counts edges per
  transition to confirm that an edge-latched STOP sees no glitches. A false STOP is the safe
  failure anyway.

History: until 2026-12-02 the stop input was the Chain Key. Its pushed events are click
classifications sent only after release (≥ 100 ms late), so STOP-5 polled its level over the
Chain bus at ≥ 100 Hz instead (3.0 ms per poll in t03). The full reasoning is in this file's git
history.

### Changes from the brief

- Brief 3.2 says STOP "fires … continuously until released. A distinct 'all clear' pulse follows
  release." Now it lasts until button A is clicked, and the all-clear follows the clear.
- Brief 2.1 says "Stop is latched … until the guide releases it". Now: until the guide clears it
  with button A.
- Brief section 1 and Figure 1 make the built-in button the **backup stop** for a failed Chain bus.
  Button A now clears STOP (STOP-3), so the backup stop moves to button B (STOP-6).
- Brief section 1 and Figure 1 put the joystick and the stop key on one Chain bus (Chain Joystick
  and Chain Key). Now the joystick is a Hat on the Hat2-Bus and the stop button is the Dual
  Button's red button on the Grove port (HW-1, HW-2).

### Open questions (deferred)

Q1 and Q2 were decided on 2026-11-30 and became STOP-6 and STOP-7. These are left for a later
decision:

| # | Question | Proposal |
|---|---|---|
| Q3 | Should a latched STOP survive a guide-unit reset (watchdog, brownout)? Today a reset would silently drop it. | Keep the latch in RTC memory, which survives resets other than power-on |
| Q4 | What should the skier feel during a long latched STOP? Continuous vibration lasts until the guide clears it. | Ask Jen and Arun; e.g. continuous for N s, then a slower repeating pattern |
| Q5 | What does the Dual Button's blue button do? (Added 2026-12-02.) | Open. Candidates: the STOP clear, in place of StickS3 button A; an attention pulse to the skier; a mode switch |
| Q6 | The tests read an unplugged or unpowered Dual Button as pressed. Under STOP-7, a disconnected stop button would latch STOP and block the clear. Keep that in the guide firmware? (Added 2026-12-02.) | Keep it: a guide unit without a working stop button should not steer. Show "stop button unplugged" and set the input-fault flag, as t05 does |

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
