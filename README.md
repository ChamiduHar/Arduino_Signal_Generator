# Harshana Robo Labs - Arduino Signal Generator


![signal Generator](signalgen (1))

A low-cost audio-range **function / signal generator** built with an Arduino Uno/Nano, a 0.96" OLED and a few push buttons. It was designed for testing amplifier ICs (LM386, TDA2030, etc.) and audio circuits, with no special DDS chip required: the waveform is produced by a software DDS (phase accumulator + lookup table) that drives an 8-bit PWM output, which is smoothed by an RC low-pass filter.

## Features

- **4 waveforms:** sine, triangle, sawtooth, square
- **Frequency:** 1 Hz - 5 kHz, with selectable step size (1 / 10 / 100 / 1000 Hz)
- **Square wave duty cycle:** 5 % - 95 %
- **Amplitude control** (10 % - 100 %) shown as **peak-to-peak voltage (Vpp)** on the display
- **Sweep mode:** logarithmic sweep 20 Hz -> 5 kHz, repeating, with 5 / 10 / 20 / 30 s sweep time and pause/play
- **Presets:** 50 Hz, 100 Hz, 440 Hz (A4), 1 kHz, 2 kHz, 5 kHz
- **Menu system** on the OLED: Signal Generator, Sweep Mode, Presets, Settings, About
- **Settings:** buzzer on/off, display brightness, startup logo on/off, Vcc calibration, reset to defaults
- **Live waveform preview** on the display
- **Buzzer feedback** on button presses
- **Output is muted while you are in the menus**
- **Everything is remembered:** frequency, waveform, step, duty, amplitude and settings are stored in EEPROM

## Hardware

| Part | Notes |
|---|---|
| Arduino Uno / Nano | ATmega328P, 16 MHz |
| OLED 0.96" 128x64 | SSD1306, I2C, address `0x3C` |
| 5 x push buttons | wired to GND (internal pull-ups are used, no resistors needed) |
| 1 x **active** buzzer | 5 V, see the note below |
| 2 x resistor + 2 x capacitor | 2-stage RC low-pass filter (see below) |
| 10 uF electrolytic capacitor | DC blocking |
| 10 k potentiometer | analog output level |
| TL072 / NE5532 (optional) | output buffer / gain stage |

### Pin connections

| Function | Arduino pin |
|---|---|
| PWM signal output | **D9** (Timer1 OC1A, fixed) |
| OLED SDA / SCL | **A4 / A5** |
| Button **WAVE** | D4 |
| Button **UP** | D5 |
| Button **DOWN** | D6 |
| Button **STEP** | D7 |
| Button **DUTY / MODE** | D8 |
| Active buzzer (+) | D12 |

Each button goes between its pin and GND. The buzzer goes between D12 and GND (use an NPN transistor such as 2N2222/BC547 with a 1 k base resistor if your buzzer draws more than about 20 mA).

> **Use an active buzzer only.** `tone()` uses Timer2, which this project needs for the sample clock, so a passive buzzer driven with `tone()` would break the signal output.

### Output circuit

```
Arduino D9 --[ R1 ]--+--[ R2 ]--+-- 10 uF --+-- 10k pot --> (op-amp) --> 100 ohm --> amplifier input
                     |          |          (+ to the filter)
                   C1 to GND  C2 to GND
```

Two-stage RC low-pass filter, cutoff about 16 kHz. Either of these works:

| R1, R2 | C1, C2 | Cutoff |
|---|---|---|
| 1 k | 10 nF (marking `103`) | ~16 kHz |
| 100 ohm | 100 nF (marking `104`) | ~16 kHz |

If the output looks stair-stepped on a scope, increase R (e.g. 220 ohm) or add a third RC stage.

The signal at the filter output is 0 - 5 V with a 2.5 V DC offset. The 10 uF capacitor (+ towards the filter) removes the DC component before the pot / op-amp / amplifier.

## Software setup

1. Install the **Arduino IDE** (or `arduino-cli`).
2. Install these libraries from *Library Manager*:
   - **Adafruit SSD1306**
   - **Adafruit GFX Library** (and **Adafruit BusIO**, if asked)
   - `Wire` and `EEPROM` are built in.
3. Put `HarshanaRoboLabs_Menu.ino` in a folder named **`HarshanaRoboLabs_Menu`** (the folder name must match the sketch name).
4. Select **Arduino Uno** or **Arduino Nano** and upload.

## Using it

On power-up a splash screen is shown and then the **Main Menu** opens.

### Menus and lists

| Button | Action |
|---|---|
| UP / DOWN | move up / down |
| STEP | select (OK), or change the highlighted setting |
| WAVE | back |

### Signal Generator

| Button | Action |
|---|---|
| WAVE (short press) | next waveform: Sine -> Triangle -> Sawtooth -> Square |
| WAVE (hold ~0.7 s) | back to the menu |
| DUTY / MODE | choose what UP/DOWN edits: **FREQ -> AMP -> DUTY** (DUTY only for square wave) |
| UP / DOWN | change the selected parameter (hold to repeat) |
| STEP | frequency step size: 1 -> 10 -> 100 -> 1000 Hz |

The selected parameter is shown underlined (frequency) or inverted (amplitude / duty).

- Frequency: 1 - 5000 Hz
- Amplitude: 10 % - 100 % in 5 % steps
- Duty cycle: 5 % - 95 % in 5 % steps

### Sweep Mode

A logarithmic sweep from 20 Hz to 5 kHz that repeats continuously. Useful for checking the frequency response of an amplifier.

| Button | Action |
|---|---|
| WAVE (short) | change waveform |
| WAVE (hold) | back to the menu |
| UP / DOWN | sweep time: 5 / 10 / 20 / 30 s |
| STEP | pause / play |

The amplitude used is the one set in the Signal Generator screen.

### Presets

Pick a ready-made frequency (50 Hz, 100 Hz, 440 Hz, 1 kHz, 2 kHz, 5 kHz). It switches to the Signal Generator with a sine wave at that frequency.

### Settings

| Item | Values |
|---|---|
| Buzzer | ON / OFF |
| Brightness | LOW / MED / HIGH / MAX |
| Startup Logo | ON / OFF |
| Vcc Cal | 4.50 V - 5.30 V (0.05 V steps) |
| Reset Settings | restores all defaults |

### Saving

Buzzer, brightness, logo and Vcc settings are saved immediately. Generator values (frequency, waveform, step, duty, amplitude) are saved about 3 seconds after the last change, or when you go back to the menu.

## Amplitude and voltage display

The amplitude is applied in software by scaling the waveform around the mid-point of the PWM range. The Vpp value on the screen is calculated as:

```
Vpp = Vcc x 255 / 256 x (amplitude %)
```

- It represents the peak-to-peak voltage **at the RC filter output**, i.e. before the potentiometer and any op-amp gain.
- For an accurate reading, measure the Arduino **5 V pin** with a multimeter and set **Settings -> Vcc Cal** to that value (USB power is often between 4.7 V and 5.2 V).
- Slight attenuation occurs towards the top of the frequency range because of the RC filter.

## How it works

- **Timer1** runs in 8-bit fast PWM mode on D9 (about 62.5 kHz carrier).
- **Timer2** raises an interrupt at 31.25 kHz. Each interrupt advances a 32-bit **phase accumulator**, reads the sample from a 256-entry sine table (or computes triangle / saw / square) and writes it to `OCR1A`.
- The RC filter removes the PWM carrier and leaves the analog waveform.
- Frequency resolution is `31250 / 2^32` Hz, which is far finer than needed.

## Limitations

- The practical maximum frequency is about **5 kHz** (31.25 kHz sample rate + RC filter). For higher frequencies or better purity, use an AD9833 DDS module or an R-2R ladder DAC.
- At low amplitude settings the PWM resolution drops (10 % amplitude leaves about 25 levels), so the waveform is coarser. Use the analog potentiometer for very low output levels.
- D9 is fixed by the hardware timer, and Timer1/Timer2 are used by this project (no `tone()`, no `analogWrite()` on D3/D9/D10/D11).
- Designed for ATmega328P boards (Uno / Nano).

## Tips for a clean signal

- Add 100 uF + 100 nF across 5 V and GND near the Arduino, and 100 nF at the op-amp supply pins.
- Add a third RC stage if PWM hiss is audible.
- Use a common ground point for the generator, op-amp and amplifier.
- Keep the signal wires short, and away from the OLED and buzzer wires.
- Test an amplifier with a 100 - 500 mVpp, 1 kHz sine first, and use a dummy load before connecting a speaker.

## Project structure

```
HarshanaRoboLabs_Menu/
└── HarshanaRoboLabs_Menu.ino
README.md
```

## Ideas for the future

- Digital potentiometer (e.g. MCP41010) for hardware amplitude control
- Configurable sweep start / end frequencies
- Output gain setting so the display shows the final voltage after the op-amp
- AD9833 or R-2R DAC version for higher frequencies

---

Made by **Harshana Robo Labs**.
