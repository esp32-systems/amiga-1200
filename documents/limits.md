# What the board can do

Measured by `source/tests/sanity` on the Olimex ESP32-P4-PC (360MHz, chip revision 1.3) on 25th December 2026. The second level cache is 256K.

**The answer : an A1200 at full speed fits.** Ordinary programs are green (under 60% of core 0). A short loop in registers, with nothing else, is amber (69%). The one thing over the limit is a full screen of HAM8 in high resolution, on core 1.

## The processor

"Times an A1200" is the 68020's own cycles done, against 14.19 million a second.

| Program | Times an A1200 | Stopped at each line, share of core 0 |
|---|---|---|
| Short loop, all in registers | 1.82 | 55% |
| Ordinary code, with subroutines | 7.6 | 13% |
| Copying chip RAM | 6.1 | 16% |
| Multiplying, as 3D does | 7.4 | 14% |
| 200K of code with no loops | 6.9 | 15% |

The short loop is the worst case because a real 68020 does those in 2 or 3 cycles each, from its cache.

## The blitter

If it never stopped : 3% of core 0 clearing, 4% copying with a shift, 13% with all its sources.

## All at once, for a second

| Program and screen | Core 0 | Core 1, for each line drawn (limit 78us) |
|---|---|---|
| Ordinary, 5 planes low resolution | 26% | 28us, and sound 2.2us |
| Ordinary, 8 planes high resolution | 23% | 58us, and 2.1us |
| Ordinary, HAM8 high resolution | 22% | 78us, and 2.1us |
| No loops, 8 planes high resolution | 28% | 67us, and 2.3us |
| Short loop, 8 planes high resolution | 69% | 57us, and 2.0us |

The copper, sprites, the chips' registers and interrupts aren't in these yet. 78us is for a line of the 256 shown : there are 313 of 64us in a frame.

## What was tried

- **A 256K second level cache, not 128K.** Copying went from 4.2 to 6.1 times, code with no loops from 5.3 to 6.9, and the slowest 8 plane line from 85us to 67us. It takes 130K of the internal RAM, and leaves 177K. 512K can't fit.
- **The 205 busiest instructions in internal RAM.** At most 5% faster, for 36K. Not kept.
- **The PC and the board agree**, by a sum of all the RAM and registers after each program.
