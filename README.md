# HO DCC decoder on a FreelyRC AM32 ESC

Turns a cheap single brushless ESC (AT32F421 chip, AM32 bootloader) into a DCC
decoder for an HO loco with a normal brushed DC motor.

> **Not yet tested on hardware.** The firmware builds and its logic passes tests
> on a PC, but it has never run on a real board. Do every step below in order,
> and do not start with a loco you care about.

1. [What you need](#1-what-you-need)
2. [Check the board and flash it](#2-check-the-board-and-flash-it)
3. [Wire the power and DCC side](#3-wire-the-power-and-dcc-side)
4. [Test without the motor](#4-test-without-the-motor)
5. [Connect the motor and light](#5-connect-the-motor-and-light)
6. [First run](#6-first-run)
7. [Set the address](#7-set-the-address)

Then: [Troubleshooting](#troubleshooting) · [Functions](#functions) ·
[CVs](#cvs) · [Reflashing](#reflashing-or-going-back-to-am32) ·
[Building](#build-and-test)

## 1. What you need

| Part | Notes |
|---|---|
| AM32 ESC | Must report `FREELYRC_F421` or `FREELYRC_V2_F421`, see step 2 |
| Bridge rectifier | 1A or more, 50V or more, for example DB107 or DF06S |
| Capacitor | 100uF, 35V electrolytic |
| Resistors, 1/4W | 22k, 5.6k, and 1k for each LED |
| LED | Headlight, also used as a tester in step 4 |
| AM32 USB linker | Or an [Arduino Nano made into one](https://wiki.am32.ca/guides/Arduino-PC-Link.html) |
| Bench supply | 12V with an adjustable current limit |
| Multimeter | For checking shorts and motor insulation |

**Track voltage:** use 14-16V. A 2-5S ESC must never see more than 21V.

## 2. Check the board and flash it

Do this on the bare ESC, before fitting any other parts. The 5.6k resistor
would interfere with the USB linker.

1. Connect linker signal to the ESC **signal** pad, and linker ground to ESC
   **ground**. Plug the linker into the PC.
2. *Then* power the ESC from the bench supply: 12V, 200mA limit, + to battery +
   and - to battery -. This order matters: the ESC stays in its bootloader only
   if the linker is already holding the signal pad high.
3. Open [am32.ca](https://am32.ca) in Chrome or Edge. Choose **Port select**,
   tick **Direct**, then **Connect**, and **Read** if the ESC does not appear.
4. Find the board name and pick the file:

   | Name shown | File |
   |---|---|
   | `FREELYRC_F421` | `build/freelyrc_v1_dcc.hex` |
   | `FREELYRC_V2_F421` | `build/freelyrc_v2_dcc.hex` |
   | Anything else | **Stop. Do not flash.** |

   The files are not in this repo: see [Build and test](#build-and-test). The
   wrong file can switch on the wrong MOSFETs and destroy the board.
5. Use **Save config** to keep a copy of the original settings.
6. Choose **Flash firmware**, the **Local** tab, and the file from the table.
   Leave **Ignore current mcu layout unticked**: that check refuses a file made
   for a different board.
7. When it finishes, disconnect the power, then the linker.

## 3. Wire the power and DCC side

Leave the motor and light off for now. Remove any battery plug or motor plugs.

![Wiring diagram](docs/wiring.svg)

| From | To |
|---|---|
| Rail B | Bridge `~` |
| Rail A | Bridge other `~` |
| Bridge `+` | ESC battery +, and capacitor + |
| Bridge `-` | ESC battery -, and capacitor - (striped side) |
| Rail A | One end of the 22k resistor |
| Other end of the 22k | ESC signal pad, and one end of the 5.6k |
| Other end of the 5.6k | ESC ground |

Either rail can be A. What matters is that the 22k is on the **track** side of
the bridge.

- **Never connect ESC ground to a rail, the loco chassis or the command
  station.** Ground is only the bridge `-`.
- If the ESC has no separate signal ground, use battery -.
- Both resistors are needed. Track voltage straight into the signal pad will
  destroy the chip.
- Cover everything with heat-shrink or Kapton tape. The chassis is often
  connected to a rail.

Before applying power, use the multimeter to check for no short between battery
+ and battery -, between the two rails, or between any two motor pads.

## 4. Test without the motor

**A. Bench supply: is anything shorted?**

1. Set 12V with a 200mA limit.
2. Connect supply **- to rail A** and **+ to rail B**. Here the polarity
   matters: the other way round holds the signal high, and the ESC waits in its
   bootloader instead of starting.
3. After a brief surge, the current should settle at a few tens of mA. If it
   stays at the limit or anything warms up, disconnect and find the fault.

**B. DCC: find phase C**

The motor pads are often unlabelled, so let the firmware show you which is C.

1. Disconnect the bench supply. Connect the command station's track output,
   with a 12V 5W car bulb in series with rail B to limit the current.
2. Select loco address **3**, throttle at **zero**, and turn **F0 on**.
3. Join the 1k resistor to the LED's long leg, and hold the free end of the
   resistor on battery +. Touch the LED's short leg to each motor pad in turn.
4. The pad that lights the LED **brightly**, and goes out with F0 off, is
   **phase C**. Mark it. The other two are A and B, in either order.

If no pad responds to F0, or more than one does, stop: do not connect the motor.

## 5. Connect the motor and light

Disconnect the power first.

1. **Isolate the motor.** Unsolder both motor wires from the pickups and the
   chassis. With the multimeter, check that neither motor terminal connects to
   either rail or to the chassis. Many older HO motors ground one brush through
   the frame, and running one like that will destroy the ESC.
2. Remove any capacitor fitted across the motor terminals: it upsets the
   speed control.
3. Solder the motor to phases **A and B**.
4. Wire the headlight: battery + to 1k resistor, to LED long leg, and LED short
   leg to **phase C**. A 12-16V lamp can go between battery + and phase C with
   no resistor.

## 6. First run

1. Hold the loco with its wheels off the track. Keep the car bulb in series.
2. Address 3, 28 or 128 speed steps. Start from speed step 1 and go up slowly.
3. If it runs backwards, swap the two motor wires, or set CV29 to 3.
4. If it races or surges, stop and see [Troubleshooting](#troubleshooting).
5. Check F0 and both directions, then remove the bulb and try it on the track.
   Feel the ESC after a few minutes.

**Limits:** there is no overheating protection. The overcurrent trip takes about
0.1s, so it protects a stalled motor but not shorted motor wires.

## 7. Set the address

Use the programming track in **direct** mode, with the motor connected. The
decoder answers by pulsing the motor, so without one nothing can be read.

- **Short address (1-127):** write it to CV1.
- **Long address (128-10239):** use your command station's long address option.
  By hand: CV17 = 192 + address / 256 (whole part), CV18 = the remainder, then
  CV29 = 34. For 4014 that is CV17 = 207, CV18 = 174.

Programming on the main works for every CV except the address, CV1, 17 and 18.

## Troubleshooting

| Problem | Check |
|---|---|
| Nothing responds | Address 3? 22k on the track side of the bridge? About 2.4-3.2V DC on the signal pad when rail A is at 12-16V + |
| Dead on a DC supply | Swap the supply leads: rail A must be - |
| Dead after flashing | AM32 settings may be blank. Reconnect as in step 2 and use **Send default config** |
| Light works, motor does not | Motor must be on A and B, not C. Then set the throttle to zero to clear an overcurrent trip |
| Motor races or surges | Set CV114 and CV115 to 0, which turns speed control off. If that runs smoothly, tune CV112, then CV114, then CV115 |
| Loco stops after 5 seconds | DCC signal lost: clean the track and wheels. The time is CV11 |
| CVs cannot be read | Motor connected? Direct mode? A capacitor above 100uF can also upset reads |
| LED glows faintly when off | Leakage through the ESC. Try 4.7k across the LED |

CV8 = 8 puts every CV back to its default, including address 3.

## Functions

| Function | Output |
|---|---|
| F0 | Phase C, switches a light to ground at track voltage. On in both directions |
| F1 | LED strip pad, 3.3V logic only |
| F2 | Telemetry pad, 3.3V logic only |

F1 and F2 can each drive one small LED: pad, 1k resistor, LED long leg, LED
short leg to ESC ground. Never connect them to track voltage.

## CVs

CV29: 2 = normal, 3 = reversed, 34 = long address, 35 = both.

| CV | Default | Meaning |
|---|---|---|
| 1 | 3 | Short address |
| 2 | 4 | Start speed |
| 3 / 4 | 10 / 8 | Acceleration / deceleration |
| 5 / 6 | 0 / 0 | Top / middle speed, 0 = full / straight line |
| 11 | 5 | Seconds without DCC before stopping, 0 = never |
| 17 / 18 | 192 / 128 | Long address |
| 19 | 0 | Consist address, add 128 to run reversed |
| 29 | 2 | Configuration, see above |
| 112 | 40 | Motor-off time before reading back-EMF, x10us |
| 113 | 0 | Back-EMF counts / 16 at full speed, 0 = measure at power-up |
| 114 | 96 | Speed control, proportional gain |
| 115 | 40 | Speed control, integral gain |
| 116 | 100 | Overcurrent trip in ADC counts, 0 = off. About 4A if the board has AM32's default 20mV/A |

## Reflashing, or going back to AM32

1. Take the loco off the track. **Never connect the USB linker while the loco is
   on powered track.**
2. Disconnect the 22k/5.6k joint from the signal pad.
3. Follow step 2 again. For stock AM32, unsolder the loco motor first, then use
   the **Release** tab instead of a local
   file, then **Apply config** with the copy you saved.

Reflashing resets all CVs, so note down any you changed.

## Build and test

    python build.py

makes `build/freelyrc_v1_dcc.hex` and `build/freelyrc_v2_dcc.hex`, and checks
that the AM32 bootloader will accept them. It needs Arm GNU Toolchain on PATH
or in `~/arm-gnu-toolchain`.

    gcc -std=c11 -O1 -Wall -Wextra core/*.c tests/test_core.c -o tests/test_core.exe
    ./tests/test_core.exe

## Not supported yet

Paged and register programming, RailCom, analogue DC running, the 28-entry
speed table, functions by consist address, directional light mapping.

## Licence

GPL-3.0, see [LICENSE](LICENSE). Pin maps and flash layout were read from AM32,
which is also GPL-3.0.

`vendor/` is not covered by it. Those files are the chip support package from
Artery (and Arm's CMSIS headers), under the terms in their file headers.
