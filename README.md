# HO DCC decoder on a FreelyRC AM32 ESC

Turns a cheap single brushless ESC (AT32F421, AM32 bootloader) into a DCC
decoder for a brushed HO loco motor.

| Part | State |
|---|---|
| `core/` DCC receiver, addressing, functions, CVs, momentum, speed control | Written, tested on a PC |
| `target/` AT32F421 board code for both FreelyRC versions | Written, builds, **never run on a board** |

Hardware findings, wiring and first power-up: [docs/hardware.md](docs/hardware.md)

## Build and test

    python build.py

makes `build/freelyrc_v1_dcc.hex` and `build/freelyrc_v2_dcc.hex`, and checks
that the AM32 bootloader will accept them. It needs Arm GNU Toolchain on PATH
or in `~/arm-gnu-toolchain`.

    gcc -std=c11 -O1 -Wall -Wextra core/*.c tests/test_core.c -o tests/test_core.exe
    ./tests/test_core.exe

## Outputs

| Function | Output |
|---|---|
| F0 | Phase C, switches a light to ground at track voltage |
| F1 | LED strip pad, 3.3V logic only |
| F2 | Telemetry pad (PB6), 3.3V logic only |

## CVs

Address 3 by default. CV 1-6, 11, 17-19 and 29 are standard. CV8 = 8 resets.

| CV | Default | Meaning |
|---|---|---|
| 112 | 40 | Motor-off time before reading back-EMF, x10us |
| 113 | 0 | Back-EMF counts / 16 at full speed, 0 = measure at power-up |
| 114 | 96 | Speed control, proportional gain |
| 115 | 40 | Speed control, integral gain (0 = none) |
| 116 | 100 | Overcurrent trip in ADC counts, 0 = off. About 4A if the board has AM32's default 20mV/A |

After an overcurrent trip, set the throttle to zero to reset it.

## Not supported yet

Paged and register programming, RailCom, analogue DC running, the 28-entry
speed table, functions by consist address, directional light mapping.

## Licence

GPL-3.0, see [LICENSE](LICENSE). Pin maps and flash layout were read from AM32,
which is also GPL-3.0.

`vendor/` is not covered by it. Those files are the chip support package from
Artery (and Arm's CMSIS headers), under the terms in their file headers.
