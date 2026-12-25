# What has been tested

## The 68020 (25th December 2026)

`make test` and `make single` in `source/components/cpu68020/test`.

| Test | Result |
|---|---|
| Random programs against Musashi's 68EC020, all of memory and the registers compared after each instruction | 10 million instructions, every handler tried. One differs, below |
| The QL project's 68000 tests (SingleStepTests), for what is the same on both | 746,649 passed, none failed. 253,411 don't apply |
| Frames, tracing, the three stacks, control registers, odd addresses, from Motorola's manual | 108 of 108 |
| The disassembler against Musashi's : lengths and names | 2,842,500 of 2,842,500 |
| The board against the PC : a sum of the registers after each of 599,350 random instructions | The same, 778DDB0B |

**Where ours and Musashi differ, and ours is kept :**

- PACK and UNPK in memory : Musashi's bytes are the wrong way round.
- CAS2.W : only the low word of a register changes. With one register for both, it gets the first operand.
- CHK2 and CMP2 : the bounds can be signed or unsigned, and all of an address register is compared.
- DIVS.W of $80000000 by -1 overflows.
- MOVEM to -(An) with An in the list stores it already decremented.
- BFFFO of a register adds to the whole offset.
- RTE of a bad frame pushes the address of the RTE. Musashi doesn't know the frames 9, A and B.
- LINK.L whose push lands on its own displacement : ours had read it already. (The one in 10 million.)

**Not as a real one :** CALLM and RTM are illegal. The PC's top byte isn't kept. The word at the PC is read when it is wanted, so a program that changes the instructions just ahead of itself sees the change.

**Faults found by these :** RTE took frames 3 and 8, which aren't a 68020's. T0 tracing was missing. On the board, a write to anything but chip RAM went to a wrong address, as the assembler's `call t0` uses t1 when it goes far.

## Phase 4 : the picture

`source/tests/pictures/pictures.py` makes 15 test pictures and a test of collisions, each as a small ROM. Our PC version and FS-UAE 3.2.35 both run them, without a window. Each picture has 16 bands with their own settings and random bitmaps. The two are compared pixel by pixel, at high resolution. `board.py` runs the same on the board, and compares its display with the PC's.

- **The same as FS-UAE** : 1 to 8 planes at low and high resolution, every fetch width, scrolling with separate odd and even planes, quarter pixel scrolling, modulos, HAM6, HAM8, half bright, dual playfield, BPLAM, windows, border blank, interlace, sprites of 16, 32 and 64 pixels, their priorities, attached pairs, high resolution sprites, sprites on the border, and one sprite shown again and again in a line.
- **Not the same** : what happens when BPLCON0 or BPLCON1 is changed while a line is being fetched. At the end of each band the planes are turned off in the middle of a line, and up to 32 pixels there can differ. Wide fetches with an unusual start (DDFSTRT $3C or $40 with FMODE 3) differ too, and FS-UAE's own planes don't agree with each other there. Super high resolution isn't compared, as FS-UAE's picture hasn't enough pixels.
- **The board** : every picture is the same as the PC's.

### Mistakes it found

- Alice sent INTENA, INTREQ and DSKSYNC to Lisa. Kickstart stopped with no interrupts.
- The copper was 2 clocks late after a WAIT, and too early to look at a WAIT straight after another.
- Sprites were one pixel to the left. They showed on lines with no bitplanes, which the chip doesn't do.
- Core 1 had not finished drawing when the display was read for a screen shot.

## Phase 5 : the blitter

- `make` in `source/components/alice/test` : 1.5 million random blits, by the quick loops and by a plain one which does each bit on its own. 0 were different. (With one logic function changed on purpose, it fails within 206 blits.) They often overlap, go backwards, fill, and go round the end of memory.
- `pictures.py areas lines` : 400 random blits and 400 random lines, each on what the last left, by our PC version and FS-UAE. The memory and the zero flags are the same.
- **Not the same** : filling with no source at all (only D). The first edge differs from FS-UAE's. It is left out, as nothing would use it.
- `times.py` : how long 21 things take, beside FS-UAE's A1200, with no picture, 4 low planes, and 4 high planes. Blits are within 1%, but for a copy or a cookie cut with 4 low planes (10%). The CPU is mostly within 15%. Divides and CIA reads with 4 high planes are the furthest out (2.0 and 1.5 times too quick).

### Mistakes it found

- What the blitter writes must go out one word later than it reads. Ours was at once.
- The B data written by a program while shifting downwards mixed in the wrong bits.
- The CPU was not held up by the display or the blitter at all. With 4 high planes an A1200 is 3.4 times slower.

## Phase 6 : floppies

- `make` in `source/components/floppy/test` : the drives' own code, with a coder and decoder in Python that share nothing with it. All 160 tracks read back, at the real speed and at 8 times. Tracks written with the sectors in any order and off byte boundaries are all kept. The signals, the identity, and once round (202.7ms) are right. ZIPs (packed, stored, with an ADZ in one) and ADZ give their disks. 200 damaged ZIPs did no harm.
- In the emulator : a copy of Workbench 1.3 writes a file, the ADF is saved, and a new start reads it back. The same from the second disk of a ZIP, which isn't changed.
- Workbench 3.1 starts from DF0 on the PC and the board, and the Install disk on the PC.

### Mistakes it found

- Paula's DMA was started before the disk had caught up, and with an old sync. Junk words came first, tracks written lost their sectors, and AmigaDOS crashed. The test in `components/floppy` couldn't show it, as it has its own small Paula.

## Phase 7 : input

- Workbench by the mouse : a drawer opened by a double click, and a menu by the right button. Typing at the CLI, with the shifted keys. Ctrl and both Amiga keys restart it.
- On the PC, played without a window : Paradroid 90 (joystick, and the arrow keys as one) and Defender of the Crown (mouse, to the map). Populous and Project-X get as far as play.
- `source/tests/games/games.py` starts games several at once and makes a sheet of pictures, with `-u` for FS-UAE's beneath, pressing the same things in both.
- **Not tried** : a real gamepad, and a USB mouse on the board.

### Mistakes it found

- Interrupts reached the CPU at once. Paula takes a few clocks, and Populous looks for the bit in that time.
- A MOVE to a register the copper can't use must stop it even after a SKIP (Paradroid 90).
- FMODE's bits 14 and 15 (lines shown twice) weren't done.
- **Not a mistake** : `Deluxe Galaga (1994)(E. Vigdal)(AGA)` has a broken picture, the same as FS-UAE's A1200.
