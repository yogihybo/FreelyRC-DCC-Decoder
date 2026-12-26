# Hardware notes

Read from AM32 commit `c2e7fd7` and AM32-bootloader commit `a9f0672`.
Nothing here has been measured on a board.

## Which board

AM32 has two FreelyRC targets. The configurator shows the name in capitals.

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

Wiring, flashing and first power-up are in the [README](../README.md).

## Parts values

- The divider gives about 3.0V at 15V track. The 22k also limits pin current
  if the voltage runs high.
- 100uF is a starting value. A larger one can upset programming-track reads.

## Why a divider and not a 2N7000

The AM32 bootloader checks the signal pad at every power-up:

- Mostly low, or toggling like DCC: it starts the application.
- Held high: it stays in the bootloader and the loco is dead.

An open-drain 2N7000 reads high whenever its rail is low or the signal is
missing. The divider rests low, which is the safe state. On a plain DC supply
that means rail A must be the negative side.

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
7. The AM32 configurator writes one continuous image and fills the gaps with
   0xFF, so flashing blanks the CV pages and the defaults are loaded next time.
   It keeps the AM32 settings page, and refuses a file whose name does not match
   the board unless "Ignore current mcu layout" is ticked.

## Not protected against

Overheating is not monitored yet. The overcurrent trip takes about 0.1s, so it
protects a stalled motor, not a dead short on the motor wires.
