# What it has that a stock A1200 hasn't

Compared with an A1200 as it was sold : 2MB, one floppy drive, no hard drive. What it lacks is in `limits.md`, and how to use these is in `usage.md`.

| | Stock | Here |
| --- | --- | --- |
| Chip RAM | An A500 has 512K | **1MB for the A500**, if chosen |
| Fast RAM | None | **0, 1, 2, 4 or 8MB**, found by autoconfig as a real board's is. None unless chosen |
| 68020 | 14.2MHz | **Turbo**, 2 to 8 times. Only the CPU is faster. The board can't always keep up with it (`limits.md`) |
| Floppy drives | One | **One to four**, and up to 16 times as fast |
| Hard drives | An extra | **Two**, each a file. New ones are made in the menu |
| A directory as a drive | None | **`/software/amiga-1200/drive`** on the card, with its files as they are. On the A500 too |
| Television | PAL or NTSC, as sold | **Either**, changed in the menu |

- **A disk is a file** : ADF, ADZ, or in a ZIP. Right, on its drive in the menu, changes to the next one.
- **What is written to a ZIP or ADZ is kept beside it**, so the original is never spoilt.
- **HDMI**, at 50Hz if the monitor shows it, in step with the Amiga. Each frame is then shown once, and never half drawn.
- **USB** keyboards, gamepads and mice. The arrow keys can be a joystick.
- **Stereo** can be narrowed, on the PC.
- **An A500, or a CD32**, in place of the A1200 (`usage.md`).
- **A debugger** (Scroll Lock) for the 68020.
- **Control from a PC**, by `source/scripts/control.py` : files, disks, keys, joystick, pictures, memory, the chips, copper lists, and where the time goes.

## Will it upset old programs?

It starts as a stock A1200 does, so only what is changed can. The usual ones are fast RAM (old games look for only 512K or 1MB), more than one drive (some loaders use its memory), and a faster drive (some loaders count on its speed).
