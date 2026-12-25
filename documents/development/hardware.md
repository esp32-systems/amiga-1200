# The hardware

What the Amiga 1200 has, as this emulator needs it. Bits are numbered from 0. **Checked** means that our version was compared with FS-UAE 3.2.35 running the same program, by the tests in `tests.md`. The rest is from Commodore's and Motorola's manuals, or general knowledge of the machine.

## Timing (PAL, and NTSC below)

| | |
| --- | --- |
| Colour clock | 3,546,895Hz. All of the emulator's time is in these |
| 68EC020 | 14.18758MHz, 4 cycles in each |
| A line | 227 colour clocks |
| A frame | 313 lines, or 313 and 312 in turn when it is interlaced : 49.92 a second |
| CIAs | A tenth of a 68000's clock, 709,379Hz : one count in 5 colour clocks |
| Floppy | 300 turns a minute, 202.7ms once round here (checked by `components/floppy/test`) |

**NTSC** : 3,579,545 colour clocks a second, not 3,546,895. Its lines are 227 and 228 clocks in turn, and a frame has 263 or 262. So there are 59.9 a second. `VPOSR` says which Agnus or Alice it is. A program can change an A1200's with BEAMCON0's bit 5, but not its crystal.

## Memory

| Address | |
| --- | --- |
| `$000000`-`$1FFFFF` | Chip RAM, 2MB. The ROM is over the start of it at reset, until CIA A's port A bit 0 is 0 |
| `$200000`-`$9FFFFF` | Fast RAM, up to 8MB, where autoconfig puts it |
| `$BFExxx`, `$BFDxxx` | CIA A, on odd addresses, and CIA B, on even ones |
| `$DA0000` | Gayle : IDE, and its interrupts at `$DA8000`-`$DAAFFF` |
| `$DE0000` | Gayle's identity |
| `$DFxxxx` | The custom chips, all of it (Dennis uses `$DF009C`) |
| `$E00000`, `$F80000` | Kickstart, 512K. A 256K one is there twice |
| `$E80000` | Autoconfig. The boards are fast RAM, and the directory drive (64K, at `$E90000`), one after the other |

The address is 24 bits.

**An A500**, as here, has 512K of chip RAM, which is there four times up to `$1FFFFF`, and 512K at `$C00000`, which is as slow. It has no Gayle, and Kickstart 1.3 is there twice. Its 68000 has 2 cycles in a colour clock, and takes 4 for any access. VPOSR says the first Agnus, and `$07C` has nothing to read. The registers of the later chips do nothing. It looks at less of an address : the CIAs are in all of `$A00000`-`$BFFFFF`, and the custom chips in `$C80000`-`$D7FFFF` and `$DE0000` as well. **Checked** (`memory.py`), but where there is nothing FS-UAE has what was last on the bus, and here it is 0.

## The CPU

- A 68EC020 : no FPU or MMU, and a 256 byte cache for instructions only.
- Words and longs can be at odd addresses, but not instructions.
- It uses chip RAM through the same bus as the display and the blitter. With 4 high resolution planes an A1200 is 3.4 times slower (checked).
- An interrupt gets to it a few clocks after its bit is on in INTREQ (Populous).

## Alice

- **The copper** waits for a place in the frame, moves a word to a register, or skips. A WAIT straight after another is looked at later than the first (checked). Reading COPJMP jumps, as writing it does (Innocent Until Caught).
- **The blitter** : three sources, 256 logic functions, shifts, masks, fills, and lines. What it writes goes out a word later than it reads (checked).
- **Bitplanes** : up to 8, fetched 16, 32 or 64 bits at a time by FMODE. DDFSTRT and DDFSTOP say where in the line.
- **Sprites** : 8, of 16, 32 or 64 pixels. They aren't shown on lines with no bitplanes (checked), unless they are let on to the border.
- A window whose right comes before its left never shuts (Dragon Wars).

## Lisa

- 256 colours of 24 bits, in eight banks of 32, each written in two halves. HAM6, HAM8, extra half brite, and two playfields.
- Low, high and super high resolution : 1, 2 and 4 pixels.

## Paula

- Four channels of 8 bit sound, 64 volumes. Channels 0 and 3 are on the left, 1 and 2 on the right. One can change the next's volume or period (checked).
- When a channel's DMA stops, it goes on as if the CPU were feeding it, and keeps its last level.
- The filter is on when CIA A's port A bit 1 is 0. It is 3dB down at 3.3kHz here.
- The disk's DMA begins at the sync word, if ADKCON bit 10 is set. DSKLEN has to be written twice.

## The CIAs

8520s : the 6526's timers, but a 24 bit counter for the time of day. CIA A's counts frames, and CIA B's counts lines.

| | A | B |
| --- | --- | --- |
| Port A | 7-6 fire buttons, 5 drive ready, 4 track 0, 3 write protected, 2 disk changed, 1 the light and filter, 0 the ROM over chip RAM | Serial and parallel lines |
| Port B | Parallel | 7 motor, 6-3 drives 3 to 0, 2 head, 1 direction, 0 step |
| FLAG | Parallel | The disk's index hole |
| Serial | The keyboard | Parallel port |

## The drives

- 80 cylinders, 2 heads, 11 sectors of 512 bytes on a track, as MFM.
- A drive says what it is when its motor goes off, a bit each time it is chosen. DF0 looks "ready" then (Bobs Bad Day).
- **Each drive takes some chip RAM from Kickstart**, and old loaders go to fixed places. So the number of drives matters.
- A disk is somewhere else in its turn each time its motor starts (Brides of Dracula).

## The board

Olimex ESP32-P4-PC : two RISC-V cores at 360MHz, 768K of internal RAM (about 570K free), 32MB of slower PSRAM, 1280 x 720. The sound socket is mono.

- **The level 2 cache is 256K** (`sdkconfig.defaults`), as the Amiga's RAM and the program are both in PSRAM. It was measured with 128K too.
- **Internal RAM is nearly all used.** Lisa's queue (79K) is a fixed array, as the largest free block was once 1K too small for it. The decoder's table (128K) doesn't fit, so is in PSRAM.
- The picture : 256 lines become 720, so each is 2 or 3 deep.
