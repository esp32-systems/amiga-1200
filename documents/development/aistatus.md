# Status, for an AI picking this up

**Version 1.2 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Started 24th December 2026, so that another model (or person) can carry on. It stands alone : read this first, then `plans.md`, then the document for the part you are working on.

**TICK EACH BOX IN `plans.md` THE MOMENT THAT PART IS DONE, BEFORE STARTING THE NEXT.** The owner watches it, and has had to say so more than once. If a box is too big to be ticked soon, split it.

## What it is

An emulator of the Amiga 1200, and of an A500 (`bus.isOld`) or a CD32 (`bus.isCD`). The A1200 has a 68EC020, 2MB of chip RAM and up to 8MB of fast RAM, the AGA chips, four floppy drives and two hard drives. It runs on the Olimex ESP32-P4-PC and, from the same code, on a PC with SDL3. That is what "twin" means here. It is C, with Python scripts. It follows the C128's design : `/aux/systems/commodore-128`, described in `/aux/systems/common/reference.md`. If the two differ, the C128 is right.

## Where it is now

**It works, on the PC and the board.** v1.1 is released, and its repository is public. All 18 phases are done. Those since v1.0 are more memory, NTSC, a directory as a drive, and the CD32 (`bus.isCD`). Seventeen games run at 50 frames a second on the board. About 1,895 were started on the PC, and none crashed it. `../usage.md` is how to use it, `tests.md` what checks it, and `components/` how each part works.

## What to do next

`../todo.md` has all that is left. **Take each thing out of there as it is done**, and add what is found.

## Working rules

- **Keep going, and don't stop to ask** (the owner, 24th December 2026). When one bit is done, do the next. Put questions in `plans.md`, with what was done meanwhile.
- **The board isn't yours.** It is `/dev/ttyACM0`, and is shared with the other projects. It can be used, but only when nobody else is : look for anything with the port open, or uploading, and wait (the owner, 25th December 2026). `make compile` builds for it without touching it.
- **On the board's SD card**, touch only `/amiga` and `/roms/amiga`. The rest is the owner's.
- **A program must work on the PC before it is tried on the board.**
- **Never commit a ROM, Workbench or a game.** They are in `roms/` and `disks/`, which git ignores. The history was written again without them : `github.md`. What is pushed is public at once.
- The owner's games are in `/tmp/h/paulscottrobson/Games/Amiga`. **That directory is only read.** What is tried is copied to `disks/` first.
- Other emulators are read for facts, and run to compare with. **None of their code is copied.** Code from the owner's own projects can be, and is listed in `sources.md`. Don't change the other projects.
- Documents are in short plain sentences, and all are `.md`. If something the user can see changes, change its document in the same commit.
- **Keep tests quick** : run parts that don't depend on each other at the same time. Leave none out.

## Traps

- **The CPU's handlers are made by a script.** Change `components/cpu68020/scripts/generate.py`, then in that directory `python3 scripts/generate.py include src`.
- **A handler mustn't call anything in the ordinary way** on the board : its registers aren't saved. `cpu_slow.S` is how it is done.
- **The board's internal memory is nearly full.** Something 1K larger can stop it starting, with "Not enough memory". The machine takes its memory before it waits for the ROM, for the same reason.
- **A display row that is taken must be given back**, or both of the board's cores stop for ever. The PC stops with a message.
- **`pictures.py` never says that all are the same.** Keep what it printed before a change, and compare.
- **Give a game 90 seconds before calling it blank.** 60 wasn't enough for 10 of them.
- **Compare with FS-UAE set up the same**, above all the number of drives. Results have been wrong because it wasn't.
- `control.py` uses a TCP port on the PC. Give each emulator its own (`-control 6570`, and `--port tcp:localhost:6570`), and only one can be connected to it at a time.
- The scratch directory in `/tmp` has a quota. Large tests go in `build/`.
