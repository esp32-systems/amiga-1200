# Plan : Amiga 1200 emulator, SDL3 and ESP32-P4-PC

**Status : started 24th December 2026.** The owner said to go through all the phases, then test and debug games, without stopping to ask. **Each box is ticked the moment it is done.**

An emulator of the Commodore Amiga 1200, built as the C128's (`/aux/systems/commodore-128`, or `c128` here) is : one set of library code, which runs in two places.

- **On the board** : the Olimex ESP32-P4-PC, with HDMI, a USB keyboard, mouse and gamepads, and the SD card.
- **On the PC** : the same code in an SDL3 window, the SD card being a directory. Only the hardware layer differs.

Facts are marked where it matters. **(measured)** is from this owner's other projects or this PC. **(check)** is from general knowledge of the Amiga or the P4, and is to be checked before code depends on it.

## What the owner asked for

- An emulator for the Amiga, using the C128 as the model.
- **The A1200 at full speed.**
- Code in `/aux/claude` can be used. Outside sources are for reference, and are not copied.
- Games to try are in `/tmp/h/paulscottrobson/Games/Amiga`.

## The answer first : is it possible?

**On the PC, yes, easily. On the board, a stock A1200 is likely but not certain, and one with fast RAM is doubtful.** So the first phase measures it before the rest is written.

| | |
| --- | --- |
| The QL project's 68000 core, small test program on the board (measured) | About 28MHz, in 68000 cycles |
| The same core, flat out in the finished QL (measured) | About 23.5MHz |
| A stock A1200, 14.19MHz 68EC020, only chip RAM (check) | Does about as much as a 14 to 17MHz 68000 |
| The same with fast RAM (check) | About twice that : 28 to 35MHz |

So the present core would use about 60 to 70% of core 0 for the processor alone, before the copper, blitter and the rest. That is "amber" as the C128's plan has it. But :

- The QL project's program ran from the board's slow flash, with none of it placed in internal RAM. The C128 project found that running from PSRAM, with the busiest code in internal RAM, matters a great deal. So there should be room for improvement. **How much isn't known until it is measured.**
- The hardest case is a short loop in the 68020's cache. That is about 2 clocks an instruction (check), or 7 million a second : only 50 of the board's cycles for each.
- **2MB of chip RAM can't fit in internal RAM** (768K, about 570K free). It has to be in PSRAM, which is slower and which the display already takes 166MB/s of. This is the biggest risk after the processor.

### What "full speed" means here

So that it can be tested :

1. 50 frames a second, with sound that doesn't break up.
2. In each frame the processor does at least what a real, stock A1200's would.
3. The blitter, copper and disk take the time a real one's do.

A frame that isn't drawn is allowed on the board under load, but is counted and shown. A slower Amiga isn't.

## Ground rules

- **Code is only copied from `/aux/claude`**, keeping its notices, and is listed in "What is reused". Nothing in the other projects is changed.
- **MAME, UAE and its relations are read for facts, and run to compare with. None of their code is copied**, nor put into other words line by line. Facts come first from Commodore's *Hardware Reference Manual* and Motorola's *68020 User's Manual*.
- Test programs that are downloaded (Musashi, as the QL's tests use) are only for tests. They are never in the emulator.
- **No ROM, Workbench or game is in the repository**, or any older commit (the reference design, 25th December 2026). Kickstart and Workbench had been, by the owner's leave of the 24th : phase 13 took them out.
- **The games directory is only read.** It is on a network drive : what is tried is first copied to `disks/`, which git ignores.
- **Licence** : MIT, as the QL core is, if possible. `c128`'s VIC came from xemu (GPL), and isn't used. A search found no mention of xemu or the GPL in the framework, the CIA, or the QL's processor and debugger. Each file's notices are checked again as it is copied.
- **Style** : as `c128` : the boxed header, `/** @brief */`, comments after code in column 85, one component for each chip, documents in short plain sentences.
- Each box is ticked the moment that part is done. A commit at the end of each phase. There is no remote yet : where it goes is the owner's choice.

## What is being emulated

| Part | What it is |
| --- | --- |
| Processor | 68EC020 at 14.18758MHz (PAL) : 24 bit addresses, 256 byte instruction cache |
| Chip RAM | 2MB |
| Fast RAM | None, as a stock one. 4MB or 8MB from the menu |
| ROM | 512K, Kickstart 3.0 or 3.1 for the A1200 |
| Alice | Copper, blitter, DMA, and the beam : 227 colour clocks a line, 313 or 312 lines |
| Lisa | 8 bitplanes, 256 colours of 24 bits, HAM6 and HAM8, extra half brite, dual playfield, 8 sprites up to 64 wide, low to super high resolution |
| Paula | Four sound channels, the disk, the serial port, interrupts |
| Two CIAs | 8520s : timers, the 24 bit event counters, keyboard, disk control |
| Gayle | The IDE hard drive |
| Drives | DF0 to DF3 from ADF, ADZ and ZIP, and a hard drive from HDF |
| Input | Keyboard, mouse, two joysticks (USB gamepads, or the keypad) |

**Not included at first** : NTSC (the menu may have it later), PCMCIA, a 68030 or better, an FPU or MMU, CD32 or its Akiko, IPF and other protected disk images, the parallel port, genlock.

**Older games** : the A1200's own start up menu (both mouse buttons) can choose the original chips (check). The emulator's menu offers the same choice directly.

## Decisions

Made here, and easy to change :

| | |
| --- | --- |
| Accuracy | The processor a whole instruction at a time, the copper and beam to the colour clock. A picture is drawn a line at a time from what was fetched, with a list of what changed in the line and where. As `c128` : nearly exact, not cycle exact |
| Processor | One new component, `cpu68020`, starting from the QL's `cpu68k` and its generator. Not a translator to RISC-V code : that is the last resort |
| Processor's timing | A table of the 68020's cycles, and an added cost for reaching chip RAM. Whether the instruction cache's contents are followed, or only allowed for, is decided by phase 1's measurements |
| Memory map | 256 pages of 64K, each with a read and a write pointer, or none for chips |
| Byte order | Chip RAM is kept as the Amiga has it. A word is swapped as it is read. Whether keeping it swapped is quicker is measured in phase 1 |
| Blitter | Does all its work when it is started, and says it is busy for as long as a real one. A slower, exact way only if a program is found to need it |
| Copper | Run up to each of its writes. The processor is stopped at the next thing due, not at every colour clock |
| Disk | Real MFM tracks, made from the ADF, through Paula's DMA. The games have their own loaders, so catching the ROM's calls isn't enough |
| Hard drive | IDE registers, so Kickstart's own `scsi.device` works with nothing patched |
| Picture | 4:3, 960 x 720, as 1280 wide would be stretched. 256 lines go in 720 rows, by some being 2 rows and the rest 3, as `flare` does. Low resolution is 3 across, high is 3 for each 2, blended. The menu has a full width choice |
| 50Hz | The board's 50Hz display, from `flare` and `c128`, with 60Hz as well. The owner has seen `flare`'s, and it seems fine |

## What is reused

| Part | From | Changes |
| --- | --- | --- |
| Build system, SDL3 runtime, layout, `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `network`, `control`, menu, settings | `c128` | Names, and the machine's commands and menus |
| The 50Hz display and mixed line heights | `flare`, the steadier of the two | None planned |
| 68000 core, its generator, disassembler, debugger and tests | `sinclair-ql` (now in `/aux/systems/waiting`) : `cpu68k` | Much : see phase 2 |
| CIA | `c128` : `cia`, compared there with VICE | The 8520 : a 24 bit counter for the time of day, and its keyboard port |
| Mouse | `c128` | The Amiga's counters, not a 1351 |
| Comparing pictures, `control.py` | `c128` : `source/tests/timing`, `source/scripts` | A new machine |

**New** : the 68020's additions, copper, blitter, bitplanes, sprites, Paula, the floppy's MFM, Gayle, autoconfig, reading ZIP and ADZ, and the machine.

`c128`'s C128, VIC, VDC, SID, 1541, Z80 and 6502 aren't used.

## Layout

```
Makefile                      top level : build, clean, emulators
source/amiga/                 the application : main.c, menu, settings, Makefile
source/components/
    common display usb hid keyboard sound storage network control      from c128
    roms/                     loading Kickstart from the storage, from c128
    chipset/                  a header : what the chips share
    cpu68020/                 the processor, generator, debugger, tests
    alice/                    beam, DMA, copper, blitter
    lisa/                     bitplanes, colours, sprites, drawing
    paula/                    sound, disk, serial, interrupts
    cia/ gayle/               8520s ; IDE
    floppy/                   ADF to MFM and back ; ZIP and ADZ
    amiga/                    memory, autoconfig, events, frame loop, keys
source/runtime/               the PC's hardware layer
source/environment/           the build system, board and PC
source/scripts/               control.py, boardlog.py, comparing pictures
source/tests/                 test applications ; tests/sanity is phase 1's
documents/                    usage, limits, enhancements, validation, components/, development/
```

A new component goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.

## How it is shared between the cores

| Core 0 | Core 1 |
| --- | --- |
| The 68020 | Drawing each line : bitplanes to pixels, colours, HAM, sprites, scaling |
| The copper, beam, interrupts and CIAs, as events | Paula's sound, from a list of writes with their times |
| Copying what the bitplanes and sprites fetch in each line | USB, SD card, network |
| The blitter, to begin with | Decoding and encoding disk tracks |

- **A line's copy** is at most about 1,280 bytes : 8 planes of super high resolution. A usual one is 200 to 320.
- **The copy is what makes it right** : a program may change memory at once afterwards.
- **Moving the blitter to core 1** is tried only if core 0 is short of time. The processor would then wait if it touches the blitter, which is what a real program does.
- Collisions are worked out only once a program reads them.

### Where memory goes on the board

| Internal RAM | PSRAM (32MB) |
| --- | --- |
| The processor's registers, decoding table and busiest instructions | Chip RAM 2MB, fast RAM up to 8MB, Kickstart 512K |
| Colours, line copies and the lists of changes | The frame buffer, 2.6MB |
| The blitter's and line drawing's inner loops | Disk tracks, the rest of the program |
| A larger level 2 cache : 256K, not today's 128K, if measured to be better | |

The 65,536 entry decoding table is 128K. If that is too much, it is made smaller by decoding in two steps.

## Phases

Each phase ends with it working on the PC and built for the board, and a commit to the local repository.

### 1. The sanity check : is it fast enough?

`source/tests/sanity`, on the board, with the display on. **Before anything else is written.** It needs no Kickstart.

- [x] A local git repository, with `disks/` and ROMs ignored.
- [x] The framework copied from `c128`'s commit `9e6d2cb`.
- [x] The QL's 68000 core and its tests copied.
- [x] The copy renamed, and the C128's own parts taken out of its build.
- [x] `testdisplay` on the PC.
- [x] `testdisplay` on the board.
- [x] The core rewritten for speed (its opcode map and generator kept) : the PC and cycles in registers, each instruction going straight to the next, quicker flags, and memory as 16 bit words in the host's order. The 68020's instructions go in now, as they are in the same generator.
- [x] It compiles for the PC and the board, with no handler on the board saving registers it needn't. (Only the ten bit field ones use the stack.)
- [x] It runs in a 24 bit map, with 2MB in PSRAM.
- [x] Its speed : a short loop, ordinary code, 200K of code without loops, copying memory, and multiplying. (Times a stock A1200 : 1.8 for a short loop, 4.2 copying, 5.3 without loops, 7.4 ordinary and multiplying.)
- [x] The same with the busiest instructions in internal RAM, and with a 128K, 256K and 512K level 2 cache. (256K kept. 512K doesn't fit. Internal RAM : 5% at most, not kept.)
- [x] The same, stopped at every line (15,625 a second). (55, 24, 19, 14 and 13% of core 0.)
- [x] A blitter's loop : filling, copying, and with all of its sources, in PSRAM. (3, 4 and 13% of core 0, if it never stopped.)
- [x] A line's copy and drawing, on core 1 : 5 planes low resolution, 8 planes high resolution, HAM8. (28, 58 and 78us, of 78.)
- [x] All of it at once, for a second : processor, blitter, 8 planes and sound. This is the one that counts. (23 to 28% of core 0 for ordinary code, 69% for a short loop. HAM8 high resolution is just over on core 1.)
- [x] The board and PC agree, by sums of all the RAM. (All five are the same.)
- [x] The figures in `../limits.md`.

| The stock A1200's work, all at once | Then |
| --- | --- |
| **Green** : under 60% of core 0 | Go on |
| **Amber** : 60 to 90% | Go on, taking the steps below in phase 2 |
| **Red** : more | Take the steps below, and skip frames. **If core 0 still can't keep up, tell the owner** : skipping frames saves the drawing and the line copies, but not the work of the processor, copper or blitter |

The steps, in order, each kept only if it measures better : busiest instructions in internal RAM ; flags worked out only when they are wanted ; pairs of instructions that are often together done as one ; instructions decoded once and kept, with writes to code noticed ; the blitter on core 1 ; and last, translating to RISC-V.

### 2. The 68020

- [x] The generator writes the 68020's instructions : long branches, `EXTB`, `LINK.L`, 32 and 64 bit multiply and divide, bit fields, `CAS` and `CAS2`, `CHK2` and `CMP2`, `PACK` and `UNPK`, `TRAPcc`, `RTD`, `BKPT`, `MOVEC`, `MOVES`, `CALLM` and `RTM`. (All but CALLM and RTM, which are illegal, as on a 68030 : nothing on an Amiga uses them.)
- [x] The addressing modes : scaled indexes, long displacements, and through memory.
- [x] Words and longs at odd addresses, which a 68000 won't do and a 68020 will.
- [x] The registers : VBR, CACR, CAAR, SFC, DFC, and three stack pointers.
- [x] The 68020's exception frames, and tracing on a change of flow. Line F for a missing FPU.
- [x] Its cycles. (From the manual's table for code in the cache, with the waits for memory added. Checked against FS-UAE in phase 10.)
- [x] The disassembler and debugger, with all of it. (The disassembler agrees with Musashi's on 2.8 million. The debugger compiles, and is tried in phase 3.)
- [x] Tests : the QL's 68000 suite for what is the same on both, and random programs against Musashi for the rest. Where they differ, Motorola's manual decides, and the reason is written down. (746,649 of the QL's, 10 million random instructions, 108 checks of exceptions and tracing.)
- [x] **Done when** the tests pass on the PC, a sample gives the same sums on the board, and phase 1 is measured again. (The board gives the same sum for 599,350 random instructions. Speed as before.)

### 3. The machine starts

- [x] Memory, the ROM over chip RAM at reset, and its checksum tested. The board's from the SD card. (The board has Kickstart 3.1 built in, from `firmware` ; `/software/amiga-1200/kick.rom` on the SD card is used instead if it is there. That was tried on the PC with 3.0, not yet on the board's card.)
- [x] The beam, events, interrupts, and both CIAs.
- [x] The copper.
- [x] Enough of the custom registers, and Alice's and Lisa's identity numbers.
- [x] `control.py` : memory, registers, keys, screen shots.
- [x] **Done when** Kickstart runs to its "insert disk" animation without a fault, seen in the debugger.  (On the PC and the board, seen in a picture from each. The board is at full speed, with 82% of core 0 used : more than the sanity check said, so there is work for phase 10.)

### 4. The picture

- [x] Bitplanes : 1 to 8, each resolution, scrolling, modulos, and the 32 and 64 bit fetches. (Compared with FS-UAE pixel by pixel : `source/tests/pictures`. Planes turned on or off, or scrolled, part way through a fetch aren't exact.)
- [x] Colours : 12 and 24 bit, the eight banks, extra half brite, HAM6 and HAM8, dual playfield.
- [x] Interlace, with both fields shown.
- [x] Changes in the middle of a line, and the display windows. (Colours land on the same pixel as FS-UAE's.)
- [x] Sprites : widths, attached pairs, more than one on a sprite's DMA, priority, collisions. (Collisions agree with FS-UAE's, but for CLXCON 0 with no sprites.)
- [x] The line copy, and drawing on core 1. (On the board, core 1 is 51 to 76% busy with the test pictures, and draws all 50 frames, but for one with 64 bit sprites and 8 planes.)
- [x] **Done when** the "insert disk" screen is right on both, and a set of test pictures agrees with the reference emulator. (On the board the test pictures are the same as the PC's.)

### 5. The blitter

- [x] Area mode : all 256 logic functions, shifts, masks, both directions, both fills.
- [x] Line mode. (400 random lines give the same memory as FS-UAE.)
- [x] The larger sizes of the later chips, the busy and zero flags, its interrupt, and its time. (Times are within 1% of FS-UAE's for most, with a picture showing or not. The CPU is slowed by the display and the blitter as an A1200's is.)
- [x] Its usual jobs (copy, clear, and cookie cut) each with their own loop.
- [x] **Done when** the quick loops give the same as a plain, slow one written straight from the manual, for a million random blits. (1.5 million, none different ; and 400 against FS-UAE.)

### 6. Floppy disks

- [x] ADF to MFM tracks, with the motor, head, side, index, and the drive's identity. (A decoder written on its own gets all 160 tracks back.)
- [x] Paula's disk DMA, with its sync word.
- [x] Writing, back to the ADF. (AmigaDOS writes a file, and it is there after starting again.)
- [x] ZIP and ADZ, with several disks in one. Ours, or the P4's own ROM routine if it suits. Written to a copy, never to the archive. (Our own. Saved in /software/amiga-1200/saves.)
- [x] The menu : disks in four drives, and changing them quickly for games on many. (F12 or Print Screen. F11 puts the next disk in.)
- [x] A faster drive, in the menu. (Workbench 3.1 is there in 36 seconds as a real one, 16 at 8 times.)
- [x] **Done when** Workbench or a plain game starts from DF0 on both. (Workbench 3.1, on both. The board keeps 50 frames a second, with 78% of core 0.)

### 7. Keyboard, mouse and joysticks

- [x] The keyboard's serial link and its handshake, and Ctrl-Amiga-Amiga.
- [x] The mouse, with its buttons.
- [x] Gamepads and the keypad as joysticks. Port 1 is either the mouse or a joystick. (The arrow keys, not the keypad, as many keyboards lack one. A cheap SNES type USB gamepad works on the board : the owner, 25th December 2026.)
- [x] **Done when** a game with a joystick and one with a mouse are both played. (Paradroid 90 and Defender of the Crown, on the PC.)

### 8. Sound

- [x] Four channels by DMA and by the processor, volumes, periods, and one changing another. (Every frequency is within 0.005%, and the levels are FS-UAE's to 0.3%.)
- [x] Left and right, mixed on the board as its output is mono. The filter. (The filter is 3dB down at 3.3kHz.)
- [x] Core 1 plays it from what core 0 copied, with times. (Done another way : core 0 adds up each line as it goes, which costs it about 4%, and core 1 filters and plays it. If phase 10 needs that 4%, it can be moved.)
- [x] **Done when** frequencies are right to 0.1%, and the owner has listened to a tune on both. (The frequencies are, to 0.005%, and four games' tunes match FS-UAE's. The owner listened to Rainbow Islands on the board and Pinball Dreams on the PC, 25th December 2026 : both are fine.)

### 9. The hard drive, and more RAM

- [x] Gayle and IDE, reading and writing an HDF. (Two drives. Checked with a file system reader of its own (`hdf.py`), so not only by the Amiga's.)
- [x] Both kinds of HDF : a whole drive, and a single partition. The games' look like the second. (The games' are single partitions.)
- [x] Fast RAM, by autoconfig, in the menu : none, 4MB or 8MB. (1MB and 2MB as well. All five sizes seen by Workbench's Avail, and filled with files.)
- [x] **Done when** Workbench installs to a hard drive and starts from it, and Dungeon Master II starts from its HDF. (Workbench on the PC on both kinds, and on the board on a single partition. Dungeon Master II on the PC, to its first menu ; FS-UAE shows the same.)

### 10. Full speed

- [x] Contention : how much bitplanes, blitter and copper slow the processor in chip RAM. (Reads, writes and fetches from chip RAM each have a cost, which grows when bitplanes or the blitter take the bus.)
- [x] The same speed tests on this and the reference emulator : within 10% of a stock A1200, on both. (The board gives the same 63 figures as the PC. On average ours take 0.94 to 1.04 of FS-UAE's time. Single kinds aren't all within 10% : with the cache on, calls with MOVEM take 1.3 times as long, copying 1.2, and divides 0.8.)
- [x] A profile on the board, of the heaviest games, and what is slow made faster. (Stardust, Breathless and Pinball Illusions on core 0, HAM on core 1. Playfields, fine lines and HAM were made quicker : Dungeon Master II went from 25 frames shown to 50.)
- [x] Turbo, on the PC and the board : only the processor is faster. (`tests/pictures/turbo.py` : at 2, 4 and 8 times, 17 kinds of program take a half, a quarter and an eighth of the time, and blits the same to 3%. CIA reads wait for the CIA's own clock. The board gives the PC's figures.)
- [x] **Done when** the ten games below run at 50 frames a second on the board, or `../limits.md` says which don't, and why. (All ten do, in play, with every frame shown : the table in limits.md.)

### 11. Real programs

- [x] The lists below, on the PC first. **A program must work on the PC before it is tried on the board.** (All tried on the PC, and the whole collection by sweep.py, without a crash. The first ten and seven of the next nine were measured on the board. UFO was only tried on the PC, and Worms wants fast RAM.)
- [x] Each result in `../validation.md` as soon as it is known, as `c128` does. (Phase 11 there has them, with those that differ from FS-UAE and are not explained.)
- [x] A script that starts each disk without a window, waits, and keeps a picture, so the whole collection can be looked through for crashes and black screens. It runs several at once, each with its own port for `control.py`. (`games.py` for some, beside FS-UAE or not, and `sweep.py` for all of them, or every Nth. Each has its own directory rather than a port.)

### 12. Documents

- [x] How to use it, its limits, what it has that a stock A1200 hasn't, and a page for each component. (`usage.md`, `limits.md`, `enhancements.md` and `components/`.)

### 13. The reference design

The owner, 25th December 2026 : "make this fit the standards in /aux/systems/common/reference.md". On the PC only, as the board can't be used at present.

- [x] The framework is the C128's newest, with nothing changed that needn't be. (`render.c` keeps its check for lost display rows.)
- [x] No chip includes the machine's header : `components/chipset`. (Twelve programs give the same picture, chip RAM and sound as before, byte for byte.)
- [x] Kickstart is a file in `/systems/roms/amiga-1200`, and is waited for. `control.py roms` and `getroms.py`. (Tried on the PC : the display lists it, and it starts when it is sent.)
- [x] `--help` has all the options, from `help.txt`.
- [x] The style : headings, column 85, underscores on private functions.
- [x] The Windows version. (Under Wine it draws the same Workbench as Linux's.)
- [x] `LICENSE` (MIT), `NOTICE`, and GitHub's build. (Never run by GitHub, as there is no remote.)
- [x] The CPU's test stands alone, and doesn't use another project's directory.
- [x] The components compared with the other systems' : `sources.md`.
- [x] The documents : `roms.md`, `install.md`, `todo.md`, and here `aistatus.md`, `hardware.md`, `sources.md`, `changes.md`, `tests.md` and `github.md`.
- [x] It builds, and its tests pass, from a clone with nothing else.
- [x] No ROM or Workbench in any commit. (The history was written again. The old one is kept, outside this directory.)
- [x] **When the board can be used** : its ROM on the SD card, the same games at the same speed, and the screen that asks for the ROM. (Seventeen games keep 49.9 to 50 frames a second.)

### 14. An A500 as well

Asked for by the owner on 25th December 2026, after Rainbow Islands crashed : it needs the 68000's shorter interrupt frames, and crashes in FS-UAE's A1200 too. It is FS-UAE's usual A500 : a 68000 at 7.09MHz, the first chips, 512K of chip RAM and 512K at $C00000, and Kickstart 1.3. The A1200's code and speed don't change.

- [x] The 68000 : a second build of the instructions from the same generator, with its own times, frames, address errors and illegal instructions. Tested against Musashi's 68000, its cycles too. (And SingleStepTests' : 1,000,060 with no failures, and the same cycles but for DIV, CHK and ADDQ.L to An.)
- [x] The machine : its memory, no Gayle, and the first chips (what they say they are, and what they don't have).
- [x] Kickstart 1.3 from `/systems/roms/amiga-1200/amiga-os-130.rom`, only needed for the A500.
- [x] Changed from the menu, the settings, the command line and `control.py`.
- [x] Its times beside FS-UAE's A500 (`times.py`). Within 1% but for a blit and copying at once (4%) with no picture ; 4% quick on average with 4 low planes, and with 4 high ones, where multiplies and divides are far too quick, as on the A1200.
- [x] Rainbow Islands plays, on the PC and the board (the owner finished its first level), and the A1200 is as it was, byte for byte.
- [x] The games that end blank on the A1200, tried on it : of 70, 37 now run, and 32 do as FS-UAE's A500 does (mostly a menu that waits for a key). Body Blows Galactic needs 1MB of chip RAM, and fails in both.
- [x] The documents.

### 15. More memory

Phases 15 to 18 were asked for by the owner on 25th December 2026, for the version after v1.0 : "add enhancements ; 1Mb Chip RAM, more Fast RAM if sensible, NTSC support optionally, have a directory in the SDCard that operates as a Hard Drive without any encoding, extended to the A500, and if it will work, the CD32". All of them are off unless chosen, so what works now stays as it is, byte for byte.

- [x] An A500 with 1MB of chip RAM, and the Agnus that goes with it. The 512K at $C00000 stays.
- [x] Fast RAM on the A500 too, 0 to 8MB. (It was there already, found by the same autoconfig. Kickstart 1.3 finds 8MB.)
- [x] Is more than 8MB sensible on the A1200 ? **No.** Its 68EC020 has 24 address lines, so all there is ends at $FFFFFF, and 8MB fills the space that autoconfig has for RAM. More would need a 68020 with all its addresses, which every memory access would pay for in speed, and Kickstart would need telling of it. Nothing in the collection is known to want it.
- [x] **Done when** Kickstart 1.3 and 3.1 find each size, Body Blows Galactic starts on the A500 (it does : its logo, and then a black screen, as in FS-UAE's with 1MB), and the speeds on the board are known. (Rainbow Islands with 1MB keeps 50, at 76% of core 0.)

### 16. NTSC

- [x] The clock (3579545 colour clocks a second), 262 and 263 lines, lines of 227 and 228 in turn, and 60 frames a second. Agnus and Alice say which they are.
- [x] Changed from the menu, the settings, the command line and `control.py`. PAL unless chosen.
- [x] Sound, drives and the CIAs' clocks follow. On the board, the display's 60Hz is in step with it.
- [x] **Done when** its lines and frames match FS-UAE's NTSC machines (`ntsc.py` : 59 of 60, and that one is FS-UAE's), and it is at full speed on the board : there is a sixth less time for each frame, but fewer lines in it. (60 frames, all shown : Workbench 79% of core 0, Banshee 79, Project-X 92 and Aladdin 95.)

### 17. A directory as a hard drive

`/software/amiga-1200/drive` on the SD card is a hard drive, SD0. Its files are ordinary ones, so a PC can put them there, and nothing is packed in an image.

- [x] A board found by autoconfig, with its own small ROM in 68000 code, that adds the device to AmigaDOS and can start from it. The code is written here, not taken from UAE. (Kickstart 1.3 and later can start from one.)
- [x] The file system : AmigaDOS's packets, answered in C from the storage component. Reading, writing, making, renaming, deleting, listing, and how much is free.
- [x] What FAT can't keep (protection bits, comments, some letters in names) goes in a small text file beside them.
- [x] On the A1200 and the A500.
- [x] **Done when** Workbench 1.3 and 3.1 start from a directory, a game's loose files run from one, files written by the Amiga read back the same on a PC, and pulling the power out loses no more than what was being written. (All on the PC, and 3.1 and the files on the board, at 50 frames while it copies. The last was tried by killing the PC version at four moments. The board's power hasn't been pulled, for the sake of the owner's card.)

### 18. The CD32

An A1200 with a CD drive, a gamepad with more buttons, 1K that keeps its contents, and Akiko, which runs them and turns pixels into planes. **It needs a CD32's own ROMs** (Kickstart 3.1 for it, and its extended ROM, 512K each), and a CD image to try. The owner gave the ROMs on 25th December 2026, as one file. CDs to try are made from the files of games the owner has, by `source/tests/files/makecd.py`.

- [x] Akiko's pixels to planes, its identity, and the memory that keeps its contents.
- [x] The gamepad's seven buttons.
- [x] The CD : ISO, and CUE with BIN, read from the SD card. Data, and music tracks mixed with Paula's.
- [x] **Done when** its own starting screen appears, a CD game plays on the PC and the board, and music tracks play. (25th December 2026. The music was a made up CD's : no real one with music has been tried.)

## The games

1,955 files, 1.9GB (counted on 24th December 2026) : 1,905 ZIP, 32 ADF, 4 ADZ and 8 RP2, and a few texts. Eight ZIPs were looked in : five hold ADFs, two an HDF, and one loose files (Doom). Names below are from the directory's list. **None has been run.**

RP2 files and loose files are left till later. Many disks are "cracked" copies with their own loaders, and some won't work on a real A1200 either. So **a game that fails is tried on the reference emulator, set up as an A1200, before it is called our fault.**

**The first ten**, simplest first, chosen to cover different parts :

| | Game | Why |
| --- | --- | --- |
| 1 | Paradroid 90 | One disk, original chips, scrolling |
| 2 | Defender of the Crown | Pictures and the mouse |
| 3 | Pinball Dreams | Smooth scrolling and music. Two disks |
| 4 | Populous | Blitter and mouse |
| 5 | Project-X | Sprites, copper and blitter together |
| 6 | Deluxe Galaga AGA | One disk, AGA |
| 7 | Pinball Illusions AGA | AGA, scrolling, four disks |
| 8 | Super Stardust AGA | AGA, with everything busy |
| 9 | Dungeon Master II AGA | A hard drive image |
| 10 | Breathless AGA | 3D, so the processor is the limit. Slow on a real, stock A1200 too |

**After those** : Banshee, Aladdin, Chaos Engine, Civilization, Diggers, Guardian, Roadkill, UFO, and Worms - The Directors Cut (all AGA), then original chip games, then the rest by the script.

## Testing

- **Parts** : the processor, blitter, MFM and memory map each have tests that run on the PC in seconds.
- **Pictures** : small test programs, drawn here and by the reference emulator, and compared pixel by pixel.
- **The machine** : started without a window, with a script to press keys and keep pictures.
- **The board** : sums of RAM and pictures, compared with the PC's.
- **Quick to run** : a long suite is in parts that don't depend on each other, run at the same time, and a script ends in about a minute unless a true answer needs longer. Nothing is left out to be quick. Speed on the PC is measured with nothing else running.

### The reference emulator

- **MAME 0.289 is installed**, and has the A1200. But it calls its own A1200 "preliminary", with imperfect graphics, so it isn't enough to judge by.
- **FS-UAE** is the main one. The owner installed it on 24th December 2026.
- Both need the same Kickstart as we do.

## Risks

| Risk | What is done |
| --- | --- |
| The board's processor isn't fast enough | Phase 1, before the rest is written |
| PSRAM is too slow with the display, blitter and processor all using it | Phase 1's test of all of it at once. Copying by DMA, and a larger cache |
| The 68020 is wrong in some rare case | There is no suite from a real 68020 to hand as there is for the 68000. Random tests, the manual, and real programs |
| Games that need exact timing | Kept in a list. The slower, exact ways are added only where a game needs them |
| Too much for internal RAM | A table of what each part uses, kept from phase 1 |

## What the owner has answered

All on 24th December 2026. Nothing is waiting for an answer.

1. **Kickstart.** *Answered, 24th December 2026* : 3.1, 3.0 and 1.3 are in `roms/`, and their Workbench disks in `disks/workbench` (they were in `firmware/`). `../roms.md` says which copies, and why. Both A1200 ones match MAME's CRCs. The Storage disks, and 3.1's Locale, are still missing : an install to a hard drive may ask for them.
2. **The board version is wanted**, as well as the PC's. The PC is first at each step.
3. **If the board falls short, frames are skipped.** The Amiga keeps its right speed, and fewer frames are drawn.
4. **FS-UAE** is installed, to compare with.
5. **The code in `/aux/claude` can be used.**
