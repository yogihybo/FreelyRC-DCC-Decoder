# Hardware notes

Read from AM32 commit `c2e7fd7` and AM32-bootloader commit `a9f0672`.
Nothing here has been measured on a board.

## Which board

AM32 has two FreelyRC targets. The configurator shows the name.

| | `FreelyRC` (FREELYRC_F421) | `FreelyRC2` (FREELYRC_V2_F421) |
|---|---|---|
| Signal pad (DCC in) | PB4, TMR3 ch1 | PA2, TMR15 ch1 |
| Phase A high / low FET | PA10 / PB1 | PA10 / PB1 |
| Phase B high / low FET | PA9 / PB0 | PA9 / PB0 |
| Phase C high / low FET | PA8 / PA7 | PA8 / PA7 |
| Phase A / B / C sense | PA0 / PA4 / PA5 | PA5 / PA4 / PA0 |
| Current / voltage sense | PA6 / PA3 | PA6 / PA3 |
| LED strip pad | PB8 | PB7 |

A board marked GMRC-2-5S-25A may or may not be one of these. Confirm the
target name before flashing: a wrong pin map can short the MOSFETs.

## Wiring

    rail A --+-- ~ bridge + --+-- ESC battery +
             |             cap |
    rail B --|-- ~ bridge - --+-- ESC battery - / ground
             |
             +-- 22k --+-- ESC signal pad
                       |
                      5.6k
                       |
                      ESC ground

    motor brushes -> phase A and phase B (insulated from the chassis)
    lamp or LED + resistor -> between bridge + and phase C

- Bridge: 1A or more. Cap: start at 100uF 35V. A large cap can upset
  programming-track reads.
- The divider gives about 3.0V at 15V track. The 22k also limits pin current
  if the voltage runs high.
- 2-5S means 21V maximum. Set the command station to 14-16V.
- Bench-test first on a current-limited supply.

## Why a divider and not a 2N7000

The AM32 bootloader checks the signal pad at every power-up:

- Mostly low, or toggling like DCC: it starts the application.
- Held high: it stays in the bootloader and the loco is dead.

An open-drain 2N7000 reads high whenever its rail is low or the signal is
missing. The divider rests low, which is the safe state.

## First power-up

1. Connect the ESC to the AM32 configurator and note the target name. Go on
   only if it is `FreelyRC` (v1 image) or `FreelyRC2` (v2 image).
2. Save a copy of its settings, and download the matching stock AM32 hex so you
   can go back.
3. Flash the matching `build/*.hex` as a local file. Do not erase the settings
   page: the bootloader needs it.
4. Bench supply at 12V with a 200mA limit, **no motor**, DCC divider connected.
   Current should stay at a few tens of mA. If it hits the limit, stop.
5. Check F0 switches phase C.
6. Fit the motor, wheels off the track, address 3, and creep up from step 1.
7. Read a CV on the programming track.
8. If it runs away or surges, set CV115 = 0 and CV114 = 0 (plain voltage
   control), then tune CV112, CV114 and CV115 in that order.

Swap the two motor wires if it runs backwards.

## How the firmware handles the traps

1. The bootloader refuses to start the application unless the byte at
   `0x08007C00` is `0x01`. That page is never written; CVs live at `0x08007000`
   and `0x08007400`, and `build.py` rejects an image that touches either area.
2. Two CV pages, so losing power during a write keeps the old or the new CVs.
3. AM32's own `BRUSHED_MODE` drives A and C together against B. This firmware
   drives A and B only.
4. Duty is capped at 95% so the high-side gate drive can recharge.
5. Back-EMF: the return leg is held low and the driven leg floats before its
   sense pin is read. The unknown divider is measured at power-up by driving
   phase A high for about 0.15ms with B floating. Whether filtering on those
   pins needs a longer CV112 is unknown.
6. The slow page erase is done ahead of time, at standstill.

## Not protected against

Overheating is not monitored yet. The overcurrent trip takes about 0.1s, so it
protects a stalled motor, not a dead short on the motor wires.
