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

- **Dream Zone** starts only at some drive speeds. It is a race, and why isn't known.
- **Panza Kick Boxing** starts with the drive at 1 and 2 times, but not 4 or 8.
- **Chambers of Shaolin** gets further in FS-UAE.
- **Clystron, Future Basket and AnotherWorld** show something different from FS-UAE, and haven't been looked into.

## Differences

- Planes switched, or scrolled, in the middle of a line's fetch : up to 32 pixels (`pictures.py`).
- Some kinds of instruction are 20 to 30% out in time (`times.py`).

## Not done

- DMS disks (45 in the collection), IPF, RP2, and games as loose files.
- NTSC.
- Encoded ROMs from Amiga Forever, with their `rom.key`.
- Core 0 : the decoder's table is in slow memory. A smaller one would fit inside the chip.
