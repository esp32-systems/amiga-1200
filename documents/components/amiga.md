# components/amiga : the machine

| File | |
| --- | --- |
| `amiga_memory.c` | The memory map, the ROM, autoconfig, and reset |
| `amiga_run.c` | Events, lines, frames, turbo, and keeping to the clock |
| `amiga_controls.c` | The keyboard's serial line, the mouse and joysticks |

## Time

It is in colour clocks (3.546895MHz). A line is 227, and the CPU does 4 cycles in each, times the turbo. The CPU runs until the next event : the line's end, the copper, the blitter, a CIA, the keyboard, an interrupt, or a drive. If it does something that brings one nearer, its run is cut short.

**The bus** : `components/chipset` is only a header, with what the chips share : the clock, chip RAM, the events, and the controls' sockets. The chips include that and each other's, as they are wired to each other, but never `amiga_module.h`. The functions in it are in this component.

**How busy it is** : `BUSSetCosts()` works out, for each line, how much longer chip RAM takes with the bitplanes and the blitter using it.

## Core 0 and core 1

`AMIInitialise()` takes all of its memory, and has no ROM until `AMISetROM()`. That is so that nothing else has broken the memory up while it waits for one.

Core 0 does the CPU, Alice, the blitter, the CIAs, the drives and adding up the sound. It puts what each line needs in a queue of 24. Core 1 draws them (`lisa.md`), and does the sound output, USB and the SD card. If core 1 falls behind, whole frames aren't drawn, but the Amiga isn't slowed.
