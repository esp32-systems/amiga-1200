# The tests

They run on the PC, and need the PC version built first (`make emulator` in `source/amiga`). Those that say FS-UAE need that too. What is still different from a real Amiga is in `../limits.md`.

| | Against | How long | |
| --- | --- | --- | --- |
| `make -C source/components/cpu68020/test test` | Musashi, and Motorola's manual | 10 seconds | The 68020 : random programs, eight at once, and exceptions. It downloads Musashi once |
| `make -C source/components/cpu68020/test single` | SingleStepTests' 68000 | 6 seconds | A million instructions, as a 68000 and as a 68020. It downloads 200MB once |
| `make -C source/components/alice/test test` | A plain blitter | 3 seconds | 1.5 million random blits |
| `make -C source/components/floppy/test test` | A decoder in Python | 11 seconds | Tracks, signals, ZIPs, and damaged ones |
| `source/tests/pictures/pictures.py` | FS-UAE | 17 seconds | The picture, each pixel, and the blitter in place. The first time is longer, as FS-UAE has to draw its own |
| `source/tests/pictures/times.py` | FS-UAE | A second, or a minute the first time | How long 21 kinds of thing take |
| `source/tests/pictures/memory.py` | FS-UAE's A500 | A second, or 10 the first time | What is where in an A500's memory, and when the blitter is busy |
| `source/tests/pictures/ntsc.py` | FS-UAE | A second, or 10 the first time | How long lines and frames are, PAL and NTSC |
| `source/tests/files/directory.py` | The disks themselves | 3 seconds | The directory drive, on both machines : two Workbench disks copied in and out, names, and starting from it |
| `source/tests/files/cd32.py` | The CD32's own libraries | 4 seconds | Akiko, a CD with data and music, the pad's buttons, and the memory that is kept. `makecd.py` there makes CDs |
| `source/tests/pictures/turbo.py` | Itself | A second | The same with turbo. After `times.py` |
| `source/tests/sound/notes.py` | FS-UAE | 23 seconds | Frequencies and levels |
| `source/tests/sound/music.py` | FS-UAE | A minute | A game's tune, after `games.py` |
| `source/tests/games/games.py`, `sweep.py` | FS-UAE, by eye | Minutes to hours | Games. Results are in `../validation.md` |

The first two, the blitter's and the floppy's need no ROM, so GitHub runs three of them (not `single`). `source/tests/pictures/board.py`, `turbo.py -b`, `source/tests/games/onboard.py` and `source/tests/sanity` use the board, so only when the owner says so.

`pictures.py` says that 4 of its 19 are the same. The other 15 have only what `../limits.md` has : planes switched in the middle of a fetch, and super high resolution. So **keep what it prints, and compare it before and after a change**.

What follows is what each found, as of 25th December 2026.

## The 68020

`make test` and `make single` in `source/components/cpu68020/test`.

| Test | Result |
|---|---|
| Random programs against Musashi's 68EC020, all of memory and the registers compared after each instruction | 10 million instructions, every handler tried. One differs, below |
| The QL project's 68000 tests (SingleStepTests), for what is the same on both | 746,649 passed, none failed. 253,411 don't apply |
| The same as a 68000 : cycles, and all that an address error leaves (the frame, and the registers), but for a jump's to an odd address : its frame is as FS-UAE's, and not as the suite's | 1,000,057 passed, none failed, 3 are wrong in the suite. The cycles are the same but for DIV (not compared), CHK, and ADDQ.L and SUBQ.L to an address register (8, where the suite has 6) |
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

## The picture

`source/tests/pictures/pictures.py` makes 15 test pictures and a test of collisions, each as a small ROM. Our PC version and FS-UAE 3.2.35 both run them, without a window. Each picture has 16 bands with their own settings and random bitmaps. The two are compared pixel by pixel, at high resolution. `board.py` runs the same on the board, and compares its display with the PC's.

- **The same as FS-UAE** : 1 to 8 planes at low and high resolution, every fetch width, scrolling with separate odd and even planes, quarter pixel scrolling, modulos, HAM6, HAM8, half bright, dual playfield, BPLAM, windows, border blank, interlace, sprites of 16, 32 and 64 pixels, their priorities, attached pairs, high resolution sprites, sprites on the border, and one sprite shown again and again in a line.
- **Not the same** : a BPLCON1 changed while a line is being fetched, by one pixel. BPLCON0 changed there is the same, at all eight clocks (`switch`). At the end of each band there can be a fetch more or less, and for lines without planes the border's black differs. Wide fetches with an unusual start (DDFSTRT $3C or $40 with FMODE 3) differ too, and FS-UAE's own planes don't agree with each other there. Super high resolution isn't compared, as FS-UAE's picture hasn't enough pixels.
- **The board** : every picture is the same as the PC's.

### Mistakes it found

- Alice sent INTENA, INTREQ and DSKSYNC to Lisa. Kickstart stopped with no interrupts.
- The copper was 2 clocks late after a WAIT, and too early to look at a WAIT straight after another.
- Sprites were one pixel to the left. They showed on lines with no bitplanes, which the chip doesn't do.
- Core 1 had not finished drawing when the display was read for a screen shot.

## The blitter

- `make` in `source/components/alice/test` : 1.5 million random blits, by the quick loops and by a plain one which does each bit on its own. 0 were different. (With one logic function changed on purpose, it fails within 206 blits.) They often overlap, go backwards, fill, and go round the end of memory.
- `pictures.py areas lines` : 400 random blits and 400 random lines, each on what the last left, by our PC version and FS-UAE. The memory and the zero flags are the same.
- **Not the same** : filling with no source at all (only D). The first edge differs from FS-UAE's. It is left out, as nothing would use it.
- `times.py` : how long 21 things take, beside FS-UAE's A1200 and A500. The A500's are within 1% with no picture, but for a blit and copying at once (4%). The A1200's, with no picture, 4 low planes, and 4 high planes. Blits are within 1%, but for a copy or a cookie cut with 4 low planes (10%). The CPU is mostly within 15%. Divides and CIA reads with 4 high planes are the furthest out (2.0 and 1.5 times too quick).

### Mistakes it found

- What the blitter writes must go out one word later than it reads. Ours was at once.
- The B data written by a program while shifting downwards mixed in the wrong bits.
- The CPU was not held up by the display or the blitter at all. With 4 high planes an A1200 is 3.4 times slower.

## Floppies

- `make` in `source/components/floppy/test` : the drives' own code, with a coder and decoder in Python that share nothing with it. All 160 tracks read back, at the real speed and at 8 times. Tracks written with the sectors in any order and off byte boundaries are all kept. The signals, the identity, and once round (202.7ms) are right. ZIPs (packed, stored, with an ADZ in one) and ADZ give their disks. 200 damaged ZIPs did no harm.
- In the emulator : a copy of Workbench 1.3 writes a file, the ADF is saved, and a new start reads it back. The same from the second disk of a ZIP, which isn't changed.
- Workbench 3.1 starts from DF0 on the PC and the board, and the Install disk on the PC.

### Mistakes it found

- Paula's DMA was started before the disk had caught up, and with an old sync. Junk words came first, tracks written lost their sectors, and AmigaDOS crashed. The test in `components/floppy` couldn't show it, as it has its own small Paula.

## Input

- Workbench by the mouse : a drawer opened by a double click, and a menu by the right button. Typing at the CLI, with the shifted keys. Ctrl and both Amiga keys restart it.
- On the PC, played without a window : Paradroid 90 (joystick, and the arrow keys as one) and Defender of the Crown (mouse, to the map). Populous and Project-X get as far as play.
- `source/tests/games/games.py` starts games several at once and makes a sheet of pictures, with `-u` for FS-UAE's beneath, pressing the same things in both.
- **Not tried** : a real gamepad, and a USB mouse on the board.

### Mistakes it found

- Interrupts reached the CPU at once. Paula takes a few clocks, and Populous looks for the bit in that time.
- A MOVE to a register the copper can't use must stop it even after a SKIP (Paradroid 90).
- FMODE's bits 14 and 15 (lines shown twice) weren't done.
- **Not a mistake** : `Deluxe Galaga (1994)(E. Vigdal)(AGA)` has a broken picture, the same as FS-UAE's A1200.

## Sound

- `source/tests/sound/notes.py` plays 20 notes, and measures the PC version's and FS-UAE's : each channel, periods from 60 to 5000, volumes, fed by the CPU, the filter, and one channel changing the next. Every frequency is within 0.005% of what it should be, on the right side. The levels are the same as FS-UAE's to 0.3%, but for the filter's.
- The filter is 3dB down at 3.3kHz, with two poles. FS-UAE's falls off sooner (0.92 for 0.97 at 1kHz) and further on less (0.21 for 0.17 at 7kHz).
- `source/tests/sound/music.py` compares a game's tune with FS-UAE's, 10 seconds at a time. 1 is the same. Pinball Dreams 0.97 to 1.00, Pinball Illusions 0.97 to 0.98, Super Stardust AGA 0.95 to 0.98, Defender of the Crown 0.88 to 0.96. Two different parts of a tune are usually 0.1 to 0.5.
- **On the board** : Pinball Dreams plays, and what goes to the sound output was looked at. **Nobody has listened to it yet, on either.**

### Mistakes it found

- When a channel's DMA stops, it keeps its last level. Ours went to 0, which clicks.

## The hard drive and more RAM

- **PC** : Workbench 3.1 formats an empty drive and copies itself to it, and starts from it, both on a single partition and on a whole drive with two. All 157 files were compared with the disk's, by a program that isn't the Amiga's (`source/scripts/hdf.py`), and are the same.
- **Board** : the same on a single partition, on the SD card. It starts from it at 50 frames a second, and the drive was fetched back : all 157 files are the same. A whole drive hasn't been tried there.
- **Games' HDFs, on the PC** : Rise of the Dragon, Dungeon Master II, Civilization AGA, Dune II and Colonization start. Most need a Workbench as the other drive, as they have no commands of their own.
- **Not a mistake** : Breathless's HDF gives up with 30, and does in FS-UAE too.
- Fast RAM of 1, 2, 4 and 8MB is seen by Workbench and holds files.
- The menu makes a new drive, and was only tried on the PC.

## Speed

- **The ten games on the board** : all at 50 frames a second in play, with every frame shown. The table is in `limits.md`. The pictures were fetched from the board and looked at.
- **Quicker drawing changes nothing** : `source/tests/pictures` gives the same as before each change, and four games gave the same 45 pictures each, old against new.
- `source/tests/pictures/turbo.py` : 17 kinds of program are 2.00, 3.98 to 4.00, and 7.8 to 8.0 times as quick. The blitter's time is the same to 3%. The board gives the PC's 21 figures at 1 and 8 times, and is within a clock at 2 and 4.

### Mistakes it found

- **The board stopped for ever in Deluxe Galaga.** A line that is only worked out for its collisions took a display row and never gave it back. When all had gone, both cores waited for each other. The PC never runs out of rows, so its version now stops with a message if one is taken and not used.
- Turbo lost the odd cycles at the end of each stretch, and the wait for a CIA didn't allow for it.
- F10 opened the debugger, but is a key on the Amiga. It is Scroll Lock now.
- HAM took 18ms of the 20 for a frame, so every other one was dropped (Dungeon Master II). It takes 12 now.
