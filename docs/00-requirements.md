# 0. Design requirements

Baseline: [Ski_Guidance_Design_Brief.pdf](../Ski_Guidance_Design_Brief.pdf), draft v0.1 (2026-11-15).
This file records requirements decided after the brief. Where the two differ, this file wins.

## Stop (decided 2026-11-25 and 2026-11-30)

| ID | Requirement |
|---|---|
| STOP-1 | **Instant.** The moment the Chain Key is pressed, STOP latches and a StateFrame with the stop flag goes out at once, without waiting for the next 20 ms tick. |
| STOP-2 | **Latched.** Releasing the Chain Key does not clear STOP. Every StateFrame keeps the stop flag set until STOP is cleared. |
| STOP-3 | **Cleared only by a click on the StickS3 button A** (front, KEY1, G11). The skier's "all clear" pulse follows the clear, not the key release. |
| STOP-4 | **Latency:** key press to StateFrame on air ≤ 15 ms worst case. End to end, it must stay under the 45 ms perceptibility threshold (brief 2.2). |
| STOP-5 | **Detection by polling the key's level** (Chain command 0xE1) at ≥ 100 Hz in its own task, not by the key's pushed events (see below). |
| STOP-6 | **Backup stop on button B** (side, KEY2, G12), for when the Chain bus fails. Pressing it latches STOP exactly like the Chain Key, and the frame also carries `kStateBackupStop`. Decided 2026-11-30 (was Q1). |
| STOP-7 | **A clear is ignored while a stop input is still held** (Chain Key or button B): STOP stays latched. Decided 2026-11-30 (was Q2). |

Status: decided, **not implemented yet**. The bench tests (t04, t05) still use the brief's
behaviour: STOP lasts while held, and button A is the backup stop.

### Why polling, not the key's pushed events

The Chain Key can push events by itself (report mode, command 0xE0), but those events are
*click classifications*, not presses. From its firmware
([M5Chain-Series-Internal-FW](https://github.com/m5stack/M5Chain-Series-Internal-FW/tree/main/Chain-Key),
`button.c`):

- **Single click:** sent only after the key is *released* and the double-click window has run out.
  That window is at least 100 ms (default 200 ms). A 70 ms tap is therefore reported about
  170–270 ms after it began, and a held key not until it is let go.
- **Long press:** sent after 3 s at the earliest.
- **No event for "pressed down".**

The status query (0xE1), by contrast, returns the **raw pin level at the moment of the query**,
with no debounce. The key's 10 kΩ / 100 nF input filter keeps that line clean.

Polling therefore bounds detection at one poll period plus one transaction. t03 measured the
transaction at 3.0 ms average and 3.4 ms maximum (115200 baud, M5Chain).

- At 100 Hz: detection ≤ 10 ms + 3.4 ms. Sending takes about 1 ms more, which meets STOP-4.
- A press is caught for certain if it lasts at least one poll period. Taps measured in t03 lasted
  51–121 ms, against a 10 ms period.

If this ever proved insufficient, the key's firmware is open source (STM32G031, with SWD and a
bootloader) and could be changed to push press edges. That is not planned.

### Changes from the brief

- Brief 3.2 says STOP "fires … continuously until released. A distinct 'all clear' pulse follows
  release." Now it lasts until button A is clicked, and the all-clear follows the clear.
- Brief 2.1 says "Stop is latched … until the guide releases it". Now: until the guide clears it
  with button A.
- Brief section 1 and Figure 1 make the built-in button the **backup stop** for a failed Chain bus.
  Button A now clears STOP (STOP-3), so the backup stop moves to button B (STOP-6).

### Open questions (deferred)

Q1 and Q2 were decided on 2026-11-30 and became STOP-6 and STOP-7. These two are left for a
later decision:

| # | Question | Proposal |
|---|---|---|
| Q3 | Should a latched STOP survive a guide-unit reset (watchdog, brownout)? Today a reset would silently drop it. | Keep the latch in RTC memory, which survives resets other than power-on |
| Q4 | What should the skier feel during a long latched STOP? Continuous vibration lasts until the guide clears it. | Ask Jen and Arun; e.g. continuous for N s, then a slower repeating pattern |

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
