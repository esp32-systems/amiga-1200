# To do

Outstanding work only. **When something is done, take it out of here**, and tick its box in `development/plans.md` if it has one. Results go in `validation.md`. As of 25th December 2026.

## For the owner

- **Listen to a tune on the PC.** On the board the sound is as a real Amiga's (the owner, 25th December 2026, Rainbow Islands).
- **Where the repository goes.** It has no remote (`development/github.md`).
- Whether it moves to `/aux/systems/amiga`, beside the others. Nothing in it depends on where it is.

## On the board

It can be used, but is shared, so wait if it is busy. The faults below come first (the owner, 25th December 2026).

- Ten seconds of Populous, Defender of the Crown, and Pinball Illusions' table and introduction again. Part of that introduction dropped frames once. Thirteen others were measured (`limits.md`).
- A real gamepad, in play.
- UFO. A whole hard drive, not one partition. `/roms/amiga/kick.rom`.
- The menu's Machine, and the version with the end of memory mended : the board has the one before.

## Faults

- **Future Wars, as an A500 with the drive at 8 times**, crashed once and restarted, and then reached its first screen. At a real drive's speed it goes straight there. FS-UAE's did at 8 times. Not looked into.

None are known on the A1200. The six games that differed from FS-UAE have been looked into : one was a fault here, and is mended. The others are in `limits.md`, "Games that fail by themselves".

## Differences

- A scroll changed in the middle of a line's fetch is one pixel from FS-UAE's, which may be FS-UAE's own. Planes turned off there in high resolution can be one fetch out (`pictures.py fetch`).
- With the cache on and no picture, all the kinds of instruction in `times.py` are within 13% of FS-UAE, but for divides (29% quicker : ours are the manual's 44 cycles). With the cache off, reads of the custom chips and short branches are about 20% slow. With 4 high planes, multiplies, divides and CIA reads are up to twice as quick.

## Not done

- DMS disks (45 in the collection), IPF, RP2, and games as loose files.
- NTSC.
- Encoded ROMs from Amiga Forever, with their `rom.key`.
- Core 0 : the decoder's table is in slow memory. A smaller one would fit inside the chip.
