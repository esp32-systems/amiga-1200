# Using it

An Amiga 1200 with Kickstart 3.1, or an A500 with 1.3, on the Olimex ESP32-P4-PC board or on a PC. PAL only.

## Building it

In `source/amiga` :

| | |
| --- | --- |
| `make emulator` | The PC version, `build/amiga` |
| `make run ARGS="..."` | The same, then run it in `source/runtime/storage` |
| `make windows` | The Windows version, `build/windows/amiga.exe` |
| `make compile` | Build it for the board, without touching the board |
| `make upload` | Build it for the board, and send it |

**Kickstart isn't included.** `roms.md` says which it is, and where it goes : `/roms/amiga` on the SD card. `install.md` has how to install a ready made version, step by step.

## The board

Put disks on the SD card, anywhere. The menu lists `/amiga` first. Its settings are in `/amiga/amiga.cfg`.

## The PC version

Run `build/amiga` in the directory that is to be its storage, or give it with `-storage`. Names given to `-df0`, `-hd0` and the menu are inside it, and begin with `/`.

| Option | |
| --- | --- |
| `-df0` to `-df3 <file>` | A disk, on the storage : ADF, ADZ, or a ZIP of them |
| `-adf0` to `-adf3 <file>` | A disk, from anywhere on the PC |
| `-hd0` `-hd1 <file>` | A hard drive (HDF), on the storage |
| `-rom <file>` | Another Kickstart, from anywhere on the PC |
| `-machine <n>` | 1200, or 500 for an A500 |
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
| Print Screen, or F12 | The menu |
| F11, Ctrl-F11 | The game's next disk, in DF0 or DF1 |
| Ctrl-F12 | Turbo : 4 times, or off |
| Ctrl-Escape | Restart |
| Scroll Lock | The debugger |

## The Amiga's keys

| PC | Amiga |
| --- | --- |
| Left Windows | Left Amiga |
| Right Windows, Menu, Right Ctrl | Right Amiga |
| End | Help |

The rest are where you would expect. Left Ctrl and both Amiga keys restart it, as on a real one.

## The menu

The Amiga stops while it is open. Arrow keys move and change, Return chooses, Delete takes a disk out. In a list of files, a letter goes to the next that starts with it.

- **DF0 to DF3.** A ZIP with several disks puts the next ones in the drives after it. Many games only look in DF0 : press F11 when they ask for the next.
- **Drives** is how many there are at least. A drive with a disk in it when the machine is reset is there too. Leave it at 1, as on a real A1200 : each drive takes some chip RAM. Of about 1,900 games, of those that start with one drive 7 don't with two, 23 with three and 33 with four.
- **Drives' speed** is 1 to 16 times a real one's. A few games' own loaders need it to be as a real one.
- **Hard drives** are HDFs, either all of a drive or one partition. **New hard drive** makes an empty one, to be formatted with Workbench's Install disk.
- **Machine** is an A1200 or an A500. It changes at once, as if just turned on, and is remembered. The A500 needs its own ROM (`roms.md`), and the menu says so if it isn't there.
- **Memory** is the 2MB of chip RAM (an A500 has 1MB), and 0 to 8MB of fast RAM. Both hard drives and memory need a restart.
- **Processor** is turbo.
- **Display** (the board) is 50Hz or 60Hz. Only 50Hz scrolls smoothly, but not every monitor shows it. RETURN twice restarts the board with the other. If you see the picture, press RETURN to keep it. If not, it goes back by itself.
- **First joystick** is the port of the first gamepad. Nearly every game wants port 2.
- **Arrow keys** can be a joystick, with Right Ctrl and Right Alt as its buttons.
- **Stereo** is how far apart the channels are. 0% is mono, which the board's socket is anyway.

## The A500

A 68000 at 7MHz, the first chips, 512K of chip RAM and 512K more, and Kickstart 1.3. It is for games that don't work on an A1200, such as Rainbow Islands. Hard drives aren't there on it, as they are the A1200's own.

## Disks that are written to

An ADF is changed. A ZIP or an ADZ isn't : what was written is kept as an ADF in `/amiga/saves`, and used instead from then on. Delete that to have the original back.

## If a game won't start

1. Try it with one drive, at a real one's speed.
2. Try no fast RAM.
3. **Try it as an A500** : Machine, in the menu. Many older games fail on a real A1200. Of 70 that ended with nothing on the screen on the A1200, 37 run on the A500, and most of the rest get to a menu.
4. `validation.md` says what was tried.

## Controlling it from the PC

`source/scripts/control.py -h` lists what it can do : copy files, change disks, press keys, take pictures, read memory and measure. `-r` is for the PC version, started with `-control`.
