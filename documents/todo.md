# To do

Outstanding work only. **When something is done, take it out of here**, and tick its box in `development/plans.md` if it has one. Results go in `validation.md`. As of 25th December 2026.

## For the owner

- **Listen to a tune on the PC.** On the board the sound is as a real Amiga's (the owner, 25th December 2026, Rainbow Islands).
- **For a CD32** (`development/plans.md`, 18) : its Kickstart 3.1 and extended ROMs, and one or two CDs as ISO or CUE and BIN, one of them with music tracks.

## Faults

None are known. The six games that differed from FS-UAE have been looked into : one was a fault here, and is mended. The others are in `limits.md`, "Games that fail by themselves".

## Differences

- A scroll changed in the middle of a line's fetch is one pixel from FS-UAE's, which may be FS-UAE's own. Planes turned off there in high resolution can be one fetch out (`pictures.py fetch`).
- With the cache on and no picture, all the kinds of instruction in `times.py` are within 13% of FS-UAE, but for divides (29% quicker : ours are the manual's 44 cycles). With the cache off, reads of the custom chips and short branches are about 20% slow. With 4 high planes, multiplies, divides and CIA reads are up to twice as quick.

## Not done

- DMS disks (45 in the collection), IPF, RP2, and games as loose files.
- NTSC.
- Encoded ROMs from Amiga Forever, with their `rom.key`.
- Core 0 : the decoder's table is in slow memory. A smaller one would fit inside the chip.
