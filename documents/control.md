# control.py

`source/scripts/control.py` controls the emulator from a PC, while it runs. It is the same for all of these emulators. What is only for this one is in `machine.py`, beside it.

- **The board** is controlled through its USB-C port, the one that it is programmed by. It needs pyserial (`pip install pyserial`). `--port` is for a port that isn't /dev/ttyACM0. The board's log is off while it talks.
- **The PC version** has to have been started with `-control`. Then use `-r`, or `--port tcp:localhost:<port>` for another port.

```
python3 source/scripts/control.py <command> ...         the board
python3 source/scripts/control.py -r <command> ...      the PC version
```

`-h` lists the commands. `-t <seconds>` is how long `run` waits, and `-v` shows what is sent.

Numbers are in hex (`$` or `0x` may go before them, `#` for decimal), but counts of frames and seconds are in decimal.

## Files

| Command | What it does |
| --- | --- |
| `ls [dir]` | list the storage (SD card) |
| `get <file> [local]` | copy a file from the storage |
| `put <local> ... [file\|dir/]` | copy a file to the storage, or several into a directory |
| `rm <file> ...` | delete files, or empty directories |
| `mv <old> <new>` | rename a file |
| `mkdir <dir>` | make a directory |
| `roms [local dir]` | put the ROMs in /systems/roms/amiga-1200 (from build/roms/amiga-1200) |

## Disks, tapes and cartridges

| Command | What it does |
| --- | --- |
| `cd [file]` | the CD in a CD32 : a CUE or ISO, or - for none |
| `drive [drive] [file]` | the same for the hard drives, 0 and 1 : an HDF. Then reset cold |
| `disk [drive] [name \| -]` | what is in the drives (0 1 2 3), or change it |
| `eject [drive]` | take a disk out |

## The machine

| Command | What it does |
| --- | --- |
| `reset [cold]` | reset, or as if it had been switched off |
| `pause` | stop it |
| `resume` | and let it go on |
| `run <frames>` | run that many frames (in decimal), then pause |
| `status` | paused or not, and the frame count |
| `speed [n]` | show or set the speed : 1-16 times, 0 flat out |
| `bench [seconds]` | run flat out for a time (default 10) : its speed |
| `cores [seconds] [speed]` | what each core is doing (default : 10 seconds, real speed) |
| `machine [1200 \| 500 \| 32]` | which it is, 1200, 500 (an A500) or 32 (a CD32), each from its own ROM |
| `build [pal \| ntsc] [fast megabytes] [chip K] [0 \| 1 : the directory drive]` | the television, megabytes of fast RAM, K of an A500's chip RAM, and the directory drive, from reset cold |
| `turbo [n]` | the CPU's speed, 1 to 8 times |
| `sound` | what was played in the last 10ms |
| `network` | its state, and its address |
| `profile [core] [lines]` | where the board's time goes, by function or line, over 2 seconds |

## Memory and registers

| Command | What it does |
| --- | --- |
| `peek <address> [count]` | show memory, as the CPU sees it |
| `poke <address> <byte> ...` | change memory |
| `chips` | where the beam is, DMA, interrupts, the display's registers and pointers |
| `dis [address] [count]` | disassemble (default : from the PC) |
| `copper [address] [count]` | a copper list (default : the first) |
| `io <register> [value]` | read a custom register (which can change it), or write it : 3 digits, or its name |
| `regs [reg=value ...]` | show the registers, or change them (D0 D1 D2 D3 D4 D5 D6 D7 A0 A1 A2 A3 A4 A5 A6 A7 PC SR) |

## Keys and joysticks

| Command | What it does |
| --- | --- |
| `key <keys> ...` | press keys, one after another. Those joined with + go together (ctrl+shift+a) ; scroll is the debugger's |
| `type <text>` | type it ; \n is RETURN |
| `joy [player] <moves> ...` | move a joystick : up down left right fire second yellow green forward back play, one after another. Those joined with + go together (left+fire), and left:20 holds it for 20 frames, left:0 until the next |
| `mouse <across> <down> [buttons]` | move the mouse, with buttons down (1 left, 2 right, 4 middle) |

## The picture

| Command | What it does |
| --- | --- |
| `shot [local]` | save the display, as a PNG file (default shot.png), or a .ppm |

A script can use it too : `import control`, `link = control.Link("tcp:localhost:6565")`, then `control.Run(link,[ "type","hello\n" ])`.
