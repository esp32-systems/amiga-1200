# To do

Outstanding work only. **When something is done, take it out of here**, and tick its box in `development/plans.md` if it has one. Results go in `validation.md`. As of 25th December 2026.

## For the owner

- **Listen to a tune, on the PC and the board.** Frequencies and levels have been measured, but nobody has listened.
- **Where the repository goes.** It has no remote (`development/github.md`).
- Whether it moves to `/aux/systems/amiga`, beside the others. Nothing in it depends on where it is.

## On the board

It can be used, but is shared, so wait if it is busy. The faults below come first (the owner, 25th December 2026).

- **Put the ROM on its SD card** before anything else : `control.py roms`, after the upload. The version on the board now has Kickstart built in, and the next one doesn't.
- The screen that says the ROM is missing.
- The speed of the ten games again. What the chips share moved to `components/chipset`, which should change nothing, but it was only built, not measured.
- A real gamepad and a USB mouse, in play. The menu.
- UFO. A whole hard drive, not one partition. `/roms/amiga/kick.rom`.
- The part of Pinball Illusions' introduction that dropped frames.

## Faults

None are known. The six games that differed from FS-UAE have been looked into : one was a fault here, and is mended. The others are in `limits.md`, "Games that fail by themselves".

## Differences

- Planes switched in the middle of a line's fetch are right in 6 of the 8 clocks tried (`pictures.py switch`). In the other two the copper seems to come 2 clocks early after a WAIT, and the rest of the picture then has the wrong data. A scroll changed there is one pixel from FS-UAE's, which may be FS-UAE's own.
- With the cache on and no picture, all the kinds of instruction in `times.py` are within 13% of FS-UAE, but for divides (29% quicker : ours are the manual's 44 cycles). With the cache off, reads of the custom chips and short branches are about 20% slow. With 4 high planes, multiplies, divides and CIA reads are up to twice as quick.

## Not done

- DMS disks (45 in the collection), IPF, RP2, and games as loose files.
- NTSC.
- Encoded ROMs from Amiga Forever, with their `rom.key`.
- Core 0 : the decoder's table is in slow memory. A smaller one would fit inside the chip.
