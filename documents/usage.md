# Using it

An Amiga 1200 with Kickstart 3.1, an A500 with 1.3, or a CD32, on the Olimex ESP32-P4-PC board or on a PC. PAL, or NTSC if chosen.

## Building it

In `source/amiga` :

| | |
| --- | --- |
| `make emulator` | The PC version, `build/amiga` |
| `make run ARGS="..."` | The same, then run it in `source/runtime/storage` |
| `make windows` | The Windows version, `build/windows/amiga.exe` |
| `make compile` | Build it for the board, without touching the board |
| `make upload` | Build it for the board, and send it |

**Kickstart isn't included.** `roms.md` says which it is, and where it goes : `/systems/roms/amiga-1200` on the SD card. `install.md` has how to install a ready made version, step by step.

## The board

Put disks on the SD card, anywhere. The menu lists `/software/amiga-1200` first. Its settings are in `/software/amiga-1200/amiga.cfg`.

## The PC version

Run `build/amiga` in the directory that is to be its storage, or give it with `-storage`. Names given to `-df0`, `-hd0` and the menu are inside it, and begin with `/`.

| Option | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-df0` to `-df3 <file>` | A disk, on the storage : ADF, ADZ, or a ZIP of them |
| `-adf0` to `-adf3 <file>` | A disk, from anywhere on the PC |
| `-hd0` `-hd1 <file>` | A hard drive (HDF), on the storage |
| `-rom <file>` | Another Kickstart, from anywhere on the PC |
| `-machine <n>` | 1200, 500 for an A500, or 32 for a CD32 |
| `-cd <file>` | A CD32's CD, on the storage : CUE with BIN, or ISO |
| `-chip <n>` | An A500's chip RAM : 512 or 1024 (K) |
| `-ntsc <n>` | 1 for an NTSC Amiga, 0 for PAL |
| `-directory <n>` | 1 : `/software/amiga-1200/drive` is a drive |
| `-fast <n>` | Megabytes of fast RAM : 0, 1, 2, 4 or 8 |
| `-turbo <n>` | The CPU's speed only, 1 to 8 times |
| `-speed <n>` | All of it, 1 to 16 times, or 0 for flat out |
| `-frames <n>` | Run this many frames, then close |
| `-screenshot <file>` `-every <n>` | Save the picture when it closes, and every n frames |
| `-dump <file>` `-wav <file>` | Save the chip RAM, and the sound |
| `-type <text>` | Type this once Workbench is likely to be ready. `\n` is RETURN |
| `-do <list>` | Press things at given frames. `source/amiga/main.c` lists them |
| `-debug` | Start stopped, in the debugger |
| `-control [port]` | Let `control.py -r` control it |
| `-storage <dir>` `-headless` | Where its storage is, and no window or sound |
| `--help` | All of them |

## Keys that aren't the Amiga's

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Ctrl-F12 | Turbo : 4 times, or off |
| Ctrl-Escape | Restart |
| Scroll Lock | The debugger |

## The debugger

| | |
| --- | --- |
| Scroll Lock | Stop, and run again |
| F5, Escape | Run |
| F7, F8 | One instruction, or over a call |
| F9 | A breakpoint at the top line, or none |
| F2 | Back to where it is |
| F1 | Restart |
| 0-9, A-F | The code's address. With Shift, the memory's |
| Up, Down | The memory, a screenful back or on |
| Tab, held | The picture |

## The Amiga's keys

| PC | Amiga |
| --- | --- |
| Left Windows | Left Amiga |
| Right Windows, Menu, Right Ctrl | Right Amiga |
| End | Help |

The rest are where you would expect. Left Ctrl and both Amiga keys restart it, as on a real one.

## The menu

The Amiga stops while it is open. Arrow keys move and change, Return chooses, Delete takes a disk out. In a list of files, a letter goes to the next that starts with it.

- **DF0 to DF3.** A ZIP with several disks puts the next ones in the drives after it. Many games only look in DF0 : choose DF0 in the menu and press Right, when they ask for the next.
- **Drives** is how many there are at least. A drive with a disk in it when the machine is reset is there too. Leave it at 1, as on a real A1200 : each drive takes some chip RAM. Of about 1,900 games, of those that start with one drive 7 don't with two, 23 with three and 33 with four.
- **Drives' speed** is 1 to 16 times a real one's. A few games' own loaders need it to be as a real one.
- **Hard drives** are HDFs, either all of a drive or one partition. **New hard drive** makes an empty one, to be formatted with Workbench's Install disk.
- **Directory drive** makes `/software/amiga-1200/drive` one of the Amiga's drives (below).
- **CD** is there for a CD32 only (below), as the hard drives are for an A1200.
- **Machine** is an A1200, an A500 or a CD32. It changes at once, as if just turned on, and is remembered. Each needs its own ROM (`roms.md`), and those whose ROM isn't there are passed over.
- **Television** is PAL or NTSC. Leave it at PAL, unless a game is an American one that is too slow or has its bottom missing.
- **Chip RAM** is 2MB in an A1200. In an A500 it is 512K, or 1MB for the few games that want it.
- **Fast RAM** is 0 to 8MB. These, and all hard drives, need a restart.
- **Processor** is turbo.
- **Display** (the board) is 50Hz or 60Hz. Only 50Hz scrolls smoothly, but not every monitor shows it. RETURN twice restarts the board with the other. If you see the picture, press RETURN to keep it. If not, it goes back by itself.
- **First gamepad** is the port of the first gamepad. Nearly every game wants port 2.
- **Arrow keys** can be a joystick, with Right Ctrl and Right Alt as its buttons.
- **Stereo** is how far apart the channels are. 0% is mono, which the board's socket is anyway.

## The A500

A 68000 at 7MHz, the first chips, 512K of chip RAM and 512K more, and Kickstart 1.3. It is for games that don't work on an A1200, such as Rainbow Islands. Hard drive files aren't there on it, as they are the A1200's own, but the directory drive is.

## The CD32

An A1200 with a CD drive and a better gamepad. Choose **CD32** as the machine, and a CD for **CD** : a `.cue` file with its `.bin` (or `.wav`) files beside it, or an `.iso`. Then "Off and on again". With no CD, its own starting screen is shown.

- **Music tracks need a CUE and BIN.** An ISO has only the data.
- **The gamepad** : A is red, B blue, X green and Y yellow, by where they are. The shoulders are its shoulders, and Start is play. With "Arrow keys" as a joystick, Right Ctrl is red, Right Alt blue, D green, S yellow, Z and A the shoulders, and Return play.
- **What games save** is kept in `/software/amiga-1200/cd32.sav`.
- Floppy drives and the directory drive work with it. It starts from a disk in DF0 if there is one, so take it out. Hard drive files don't.

## Games for WHDLoad

These are packs with a `.slave` file. They run on the A1200 from the directory drive, whichever machine they came from, and need more than is here :

1. Copy a Workbench disk to `/software/amiga-1200/drive`, so that it starts from it (below).
2. Put `WHDLoad` (free, from whdload.de) in its `C`, and unpack the game beside it.
3. Most want a Kickstart as a file, in `Devs/Kickstarts` : `kick40068.A1200` or `kick34005.A500`, each with its `.RTB` file, from `skick` on Aminet.
4. Choose 8M of Fast RAM. In a Shell, go to the game's directory and type `WHDLoad <its slave> PRELOAD`.

## A directory as a drive

Turn on **Directory drive** in the menu, and restart. What is in `/software/amiga-1200/drive` on the card is then a disk called Files, in the drive SD0. They are ordinary files : put them there with a PC, and look at what the Amiga wrote with one. It is off unless chosen, as some games don't like anything extra.

- **To start from it**, copy all of a Workbench disk there (`copy df0: sd0: all clone`). It is started from if it has an `s/startup-sequence` and there is no disk in DF0.
- **Names** are the same on both, but what a card can't have in a name becomes a code : a \ is `%5C`.
- **`.amiga`** in a directory is a text file that keeps what a card can't : protection, comments and dates. The Amiga doesn't see it. It does no harm to delete it.
- Don't take the card out, or change the files with `control.py`, while the Amiga is using them.

## Disks that are written to

An ADF is changed. A ZIP or an ADZ isn't : what was written is kept as an ADF in `/software/amiga-1200/saves`, and used instead from then on. Delete that to have the original back.

## If a game won't start

1. Try it with one drive, at a real one's speed.
2. Try no fast RAM.
3. **Try it as an A500** : Machine, in the menu. Many older games fail on a real A1200. Of 70 that ended with nothing on the screen on the A1200, 37 run on the A500, and most of the rest get to a menu.
4. `validation.md` says what was tried.

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
