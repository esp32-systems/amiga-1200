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

## Phase 8 : sound

- `source/tests/sound/notes.py` plays 20 notes, and measures the PC version's and FS-UAE's : each channel, periods from 60 to 5000, volumes, fed by the CPU, the filter, and one channel changing the next. Every frequency is within 0.005% of what it should be, on the right side. The levels are the same as FS-UAE's to 0.3%, but for the filter's.
- The filter is 3dB down at 3.3kHz, with two poles. FS-UAE's falls off sooner (0.92 for 0.97 at 1kHz) and further on less (0.21 for 0.17 at 7kHz).
- `source/tests/sound/music.py` compares a game's tune with FS-UAE's, 10 seconds at a time. 1 is the same. Pinball Dreams 0.97 to 1.00, Pinball Illusions 0.97 to 0.98, Super Stardust AGA 0.95 to 0.98, Defender of the Crown 0.88 to 0.96. Two different parts of a tune are usually 0.1 to 0.5.
- **On the board** : Pinball Dreams plays, and what goes to the sound output was looked at. **Nobody has listened to it yet, on either.**

### Mistakes it found

- When a channel's DMA stops, it keeps its last level. Ours went to 0, which clicks.

## Phase 9 : the hard drive and more RAM

- **PC** : Workbench 3.1 formats an empty drive and copies itself to it, and starts from it, both on a single partition and on a whole drive with two. All 157 files were compared with the disk's, by a program that isn't the Amiga's (`source/scripts/hdf.py`), and are the same.
- **Board** : the same on a single partition, on the SD card. It starts from it at 50 frames a second, and the drive was fetched back : all 157 files are the same. A whole drive hasn't been tried there.
- **Games' HDFs, on the PC** : Rise of the Dragon, Dungeon Master II, Civilization AGA, Dune II and Colonization start. Most need a Workbench as the other drive, as they have no commands of their own.
- **Not a mistake** : Breathless's HDF gives up with 30, and does in FS-UAE too.
- Fast RAM of 1, 2, 4 and 8MB is seen by Workbench and holds files.
- The menu makes a new drive, and was only tried on the PC.

## Phase 10 : speed

- **The ten games on the board** : all at 50 frames a second in play, with every frame shown. The table is in `limits.md`. The pictures were fetched from the board and looked at.
- **Quicker drawing changes nothing** : `source/tests/pictures` gives the same as before each change, and four games gave the same 45 pictures each, old against new.
- `source/tests/pictures/turbo.py` : 17 kinds of program are 2.00, 3.98 to 4.00, and 7.8 to 8.0 times as quick. The blitter's time is the same to 3%. The board gives the PC's 21 figures at 1 and 8 times, and is within a clock at 2 and 4.

### Mistakes it found

- **The board stopped for ever in Deluxe Galaga.** A line that is only worked out for its collisions took a display row and never gave it back. When all had gone, both cores waited for each other. The PC never runs out of rows, so its version now stops with a message if one is taken and not used.
- Turbo lost the odd cycles at the end of each stretch, and the wait for a CIA didn't allow for it.
- F10 opened the debugger, but is a key on the Amiga. It is Scroll Lock now.
- HAM took 18ms of the 20 for a frame, so every other one was dropped (Dungeon Master II). It takes 12 now.

## Phase 11 : real programs

`source/tests/games/sweep.py` starts every game in the collection, about 1,890, presses keys, buttons and the mouse, and keeps pictures. **None has crashed the emulator.** Those with nothing on the screen at the end were run beside FS-UAE, set up as an A1200 and pressed the same.

**Of 129 that ended blank at first, 59 now run**, by what is below. The other 70 were looked at beside FS-UAE. In the first comparison FS-UAE had four drives with every game, as ours had, and each drive takes chip RAM that old loaders need : those results were wrong and it was done again with a drive for each disk. Most of the 70 do the same in both. These do not, or are not certain :

- **Dream Zone** starts in FS-UAE, and here only at some drive speeds. Which ones changed when the disk's turning did, so it is a race. When it fails its process is waiting for an answer from DOS, and the drives' processes are idle. Why is not known.
- **Panza Kick Boxing** starts with the drive at 1 and 2 times, as in FS-UAE, but not at 4 or 8.
- **Clystron, Future Basket and AnotherWorld** show something different from FS-UAE, and have not been looked into.
- **Chambers of Shaolin** gets further in FS-UAE. Its title moves the stack, and its last RTS then goes to address 0. It runs through what its loader left in low memory, and whether it lives depends on the timing. Here it does with the drives at 16 times, one of the two copies does at 1, and neither at 8.

**309 more ended on a picture that did not change**, and were put beside FS-UAE too, the least alike first. Nine of the 13 sheets were looked at (the other four are of the most alike). Nearly all are the same : a menu, a language to choose, a disk to put in, or the Workbench. The differences :

- **Starglider 2, Brides of Dracula** : mistakes here, now put right (below).
- **Panza Kick Boxing** : see above.
- **Garfield's Winter Tail** was at its menu, and starts with the fire button.
- Dragonslayer, Battle Command, Midwinter and Predator get further here than in FS-UAE, and Gem'x and Space Assault show text that it does not.

**The whole collection again, with one drive for each disk** (60 seconds each, all but the Starglider 2 correction in) : 1,895 started, 1,352 run, 390 end on a still picture, 96 blank, 55 have no ADF, 2 can't be read. None crashed. 30 of the 96 were not among the 70 before :

- 10 were still loading, and run when given 90 seconds. (The first sweep gave them that.)
- 20 are blank at 90 seconds. Beside FS-UAE they are the same or fail there too, but for Geisha, which goes past its first screen here. Two of them (Ork, Gobliiins 2) are not blank, but text in one colour.
- **Kick Off** is black with one drive, here and in FS-UAE, and runs here with two (`drives 2`).

### Mistakes it found

| What | Seen in |
| --- | --- |
| DF0 must say what it is when its motor is off, which looks like "ready" | Bobs Bad Day |
| A drive that is chosen just as the motor signal goes off is on | Bobs Bad Day |
| The copper is done a line at a time, ahead of the CPU. When the CPU stops it, what it did later in that line must be forgotten : Kickstart's empty window had replaced the program's | Starglider 2 |
| A disk is somewhere else in its turn each time its motor starts. It had been where it stopped, and a loader's tries (203.2ms each) kept time with it (202.7ms), and missed the index hole for 20 seconds on one track | Brides of Dracula |
| The custom chips are at all of $DFxxxx, not only $DFF000 | Dennis, which uses $DF009C |
| A display window whose right comes before its left never shuts | Dragon Wars, Arnhem, Omniplay Basketball |
| Reading COPJMP jumps, as writing it does | Innocent Until Caught |
| Extended ADFs | Some with their own kind of track |

**The number of drives matters.** The test had always fitted four, and Kickstart gives each one some chip RAM. Old loaders go to a fixed place, which is then in use. 33 of the 129 were only this. So there is now one drive, and any other that has a disk in when the machine is reset.

**So a result with the wrong set-up was called the game's fault.** Several had been put down as failing in both emulators, when it was only that both had been run that way, or that a fault was still there : Alpha Wave, Centurion, Ghouls and Ghosts, Seven Cities of Gold, Gotcha, Cybernoid, Saint Dragon, Spirit of Excalibur, Ninja Mission, Jinks and Phobia. All of these run.

### Games not at fault, and not ours

- Deluxe Galaga AGA (Vigdal) has a broken picture, and so has Monster Grand Slam. Both do in FS-UAE.
- Worms - The Directors Cut starts again while loading on a stock A1200, in both. With 4MB of fast RAM it gets to its menu.
- Galaga Deluxe stops at a virus checker's warning, in both.
- Soccer Kid shows green rubbish and then nothing, in both.
- Breathless's floppies have a menu before the game : Escape goes on from it. Its first question is answered with OK.
