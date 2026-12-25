# components/amiga : the machine

| File | |
| --- | --- |
| `amiga_memory.c` | The memory map, autoconfig, and reset |
| `amiga_run.c` | Events, lines, frames, turbo, and keeping to the clock |
| `amiga_controls.c` | The keyboard's serial line, the mouse and joysticks |

## Time

It is in colour clocks (3.546895MHz). A line is 227, and the CPU does 4 cycles in each, times the turbo. The CPU runs until the next event : the line's end, the copper, the blitter, a CIA, the keyboard, an interrupt, or a drive. If it does something that brings one nearer, its run is cut short.

**The bus** : `AMISetBus()` works out, for each line, how much longer chip RAM takes with the bitplanes and the blitter using it.

## Core 0 and core 1

Core 0 does the CPU, Alice, the blitter, the CIAs, the drives and adding up the sound. It puts what each line needs in a queue of 24. Core 1 draws them (`lisa.md`), and does the sound output, USB and the SD card. If core 1 falls behind, whole frames aren't drawn, but the Amiga isn't slowed.
