# diy_timecode_generator_and_digislate
DIY SMPTE LTC timecode generator for digital film cameras, built on an ESP32 (WEMOS/LOLIN32 Lite) with a DS3231 real-time clock, plus a timecode display for a digital film slate.
Originally based on the DIY Timecode Generator by Tim Kunz (https://github.com/mitkunz/diy_timecode_generator) but rewritten with Gemini Pro 3.1 and Claude Opus 5.5.

## Features
- SMPTE 12M LTC, 24 or 25 fps (non-drop-frame), selected with a switch
- Time-of-day timecode from a DS3231 RTC
- Low drift: the DS3231's 1 Hz output is the timing reference, so the generator is as accurate as the DS3231 (±2 ppm, about 1 frame per 6 hours)
- On/off switch with deep sleep, so the battery can stay connected and charge over USB in either position
- Set the clock from a phone through a built-in Wi-Fi access point and web page
- Output on a 3.5 mm jack (TRRS breakout), switchable between line level (TC-IN) and mic level (audio track)
- BNC output can be added later without code changes
- Runs on a 3.7 V LiPo connected to the board's JST-PH 2.0 socket

## Hardware
| Part | Notes |
|---|---|
| WEMOS/LOLIN32 Lite (ESP32) | Has a LiPo charger and a JST-PH 2.0 socket |
| 3.7 V 1S LiPo with JST-PH 2.0 plug | **Check the polarity:** JST batteries are not wired the same way by every maker |
| DS3231 RTC breakout (e.g. ZS-042) | Must run on 3.3 V. See the [ZS-042 note](#ds3231--zs-042-note) |
| CR2032 coin cell | Keeps the RTC running while the generator is off |
| TRRS 3.5 mm breakout board | Timecode output |
| BNC jack (optional) | Can be added later |
| 2× SPST/SPDT switch | Power on/off, 24/25 fps |
| 1× SPDT switch | Selects line or mic level |
| Resistors | 330 Ω, 220 Ω, 10 kΩ, 100 Ω, 100 kΩ (optional for tuning mic level: 10 Ω, 5.1 kΩ) |
| Capacitors | 1× 100 nF ceramic (marked "104"), 2× 10 µF electrolytic |
| Perfboard, wire, solder | |

## Required Boards / Libraries
- [Arduino-ESP32](https://github.com/espressif/arduino-esp32) **core 3.x** (ESP-IDF 5.x). Board: *WEMOS LOLIN32 Lite*
- [RTClib](https://github.com/adafruit/RTClib) (Adafruit)
- Wire, WiFi, WebServer (included in the ESP32 core)

## Pin Definitions
All pins can be changed at the top of `LTC_Timecode_Generator.ino`.

| Define | GPIO | Connected to |
|---|---|---|
| `PIN_LTC_OUT` | 25 | LTC output → analog output stage |
| `PIN_FPS_SWITCH` | 27 | Switch to GND: closed = 24 fps, open = 25 fps |
| `PIN_POWER_SWITCH` | 32 | Switch to GND: closed = ON, open = OFF (deep sleep) |
| `PIN_RTC_SQW` | 26 | DS3231 SQW (1 Hz reference) |
| `PIN_RTC_POWER` | 33 | DS3231 VCC (the RTC runs on its coin cell while the generator is off) |
| `PIN_I2C_SDA` | 19 | DS3231 SDA |
| `PIN_I2C_SCL` | 23 | DS3231 SCL |
| `PIN_LED` | 22 | On-board LED (active low) |

DS3231 GND goes to ESP32 GND. The power switch has to be on an RTC-capable GPIO, because it wakes the ESP32 from deep sleep.

## Output Stage
The GPIO puts out a 3.3 V square wave. Resistors bring it down to camera level, and C1 slows the edges to the ~25 µs rise time that SMPTE 12M calls for. The circuit uses only common parts from a standard resistor and capacitor kit.

```
 GPIO25 --[R1 330R]--+--------------+--[R3 10k]--+------------- MIC tap
                     |              |            |
                 [R2 220R]  [C1 100nF "104"] [R4 100R]
                     |              |            |
                    GND            GND          GND
                     ^
                     +--- LINE tap = node R1/R2/C1/R3 (~1.2-1.3 Vpp)

                   C2 = 2x 10µF electrolytic, minus to minus in series (bipolar, ~5 µF)
 LINE tap ----o\
                o---(+ 10µF -)(- 10µF +)---+---- TRRS Tip + Ring1     (later: BNC center)
 MIC tap  ----o                            |
              LINE/MIC switch (SPDT)   [R5 100k]
                                           |
 GND --------------------------------------+---- TRRS Ring2 + Sleeve  (later: BNC shield)
```

- **Where to take the line signal:** at the node between R1 and R2, where C1 and R3 also connect. Not directly at GPIO 25: that would be 3.3 Vpp with far too steep edges.
- **LINE (~1.2–1.3 Vpp, ~130 Ω source):** for timecode inputs (e.g. BMPCC, Z CAM, RED, sync boxes).
- **MIC (~13 mVpp):** for microphone inputs that record timecode as an audio track. If it is too loud, use R4 = 10 Ω (~1.3 mVpp). If it is too quiet, use R4 = 220 Ω (~28 mVpp) or R3 = 5.1 kΩ (~25 mVpp).
- **Why R1/R2 have such low values:** only then does the 100 nF capacitor give the right rise time (τ = 330 Ω ∥ 220 Ω × 100 nF ≈ 13 µs, 10–90 % ≈ 29 µs; SMPTE asks for 25 ± 5 µs). GPIO 25 supplies at most ~10 mA.
- **C2** blocks DC and protects the circuit from the plug-in power of mic inputs. Two electrolytic capacitors in series with minus facing minus act as a bipolar capacitor. That matters because the DC can come from either side: from the generator in line mode, from the camera's plug-in power in mic mode.
- **TRRS:** Tip and Ring1 are joined, so both TRS (stereo) and TRRS cables work.
- **BNC:** connect the center pin to the same point as TRRS Tip (after C2) and the shield to GND. Use line level for BNC.

## Usage
- **Power switch ON:** the ESP32 boots, reads the RTC, and timecode starts after 1–2 s.
- **Power switch OFF:** output, Wi-Fi and RTC supply are switched off and the ESP32 goes into deep sleep.
- **24/25 fps switch:** the change takes effect at the next full second.
- **Set the clock:** for 5 minutes after power-on a Wi-Fi access point is active. It stays on while a device is connected.
  - SSID: `LTC-Generator`, password: `timecode` (change them in the code)
  - Open `http://192.168.4.1`
  - **"Handyzeit übernehmen"** copies the phone's time on the full second (accurate to about 1 frame). You can also enter a time by hand.
  - The page shows the running timecode, the frame rate, the measured ESP32 crystal error (ppm) and the RTC temperature.

### Status LED
| Pattern | Meaning |
|---|---|
| Short flash every second | Timecode running |
| Long flash every second | Timecode running, Wi-Fi active |
| Fast blinking | Error: no 1 Hz signal from the DS3231 (check SQW wiring) |

Debug output is available on the serial monitor at 115200 baud (`DEBUG_SERIAL`).

## How It Works
- The DS3231's 1 Hz square wave (SQW) triggers an interrupt. Each second starts exactly on its falling edge with frame 00.
- Inside a second, a 1 MHz hardware timer outputs the 80-bit LTC frames as biphase-mark half-bits. The timer is measured against the SQW edges all the time, so the ESP32 crystal's error is cancelled out.
- Every 10 seconds, and after the clock is set, the timecode is compared with the RTC registers and corrected if needed.
- The polarity correction bit is set to match the frame rate (bit 59 at 25 fps, bit 27 at 24 fps). User bits are zero.

## DS3231 / ZS-042 note
The common ZS-042 module has a charging circuit for a rechargeable LIR2032 cell. With a normal CR2032, remove the charging diode or its 200 Ω resistor, or the coin cell can be damaged.

## Digislate (Timecode_Matrix.ino)
`Timecode_Matrix.ino` drives a 4-in-1 MAX7219 LED matrix as a timecode display for a slate. It is still based on the older generator and syncs over ESP-NOW. **The new LTC generator does not send ESP-NOW yet**, so the slate cannot sync with it at the moment.

I cannot guarantee that this code will work for everyone and with different components than the ones I use.
Use this code at your own risk.
