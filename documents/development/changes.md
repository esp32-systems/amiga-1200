# Changes

What has changed, newest first. Commits have the detail.

## 1st January 2027 : version 1.8

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.7

- **On the SD card, everything but the ROMs is in `/software/amiga-1200`**, which was `/amiga-1200`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/amiga-1200`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.6

- **On the SD card, the ROMs go in `/systems/roms/amiga-1200`**, which were in `/amiga-1200/system`. Move yours, or it won't find them.
- **Supercars runs, as an A500.** It showed only changing colours. It decodes itself as it runs, and makes errors on purpose to stop anybody from watching. A 68000 that jumps to an odd address keeps where the jump was, and doesn't trace it.
- **Deluxe Galaga's picture is right.** It was garbled, as AGA's wide fetches leave out part of a line's modulo, and stop sooner than this did.
- The processor keeps all 32 bits of its program counter, as a real one does, though only 24 reach the memory.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.5

- **On the SD card, everything is in `/amiga-1200`** : the ROMs in `/amiga-1200/system`, which were in `/roms`. It was `/amiga` for the rest. Move yours, or it won't find them.

## 28th December 2026 : version 1.4

- **The debugger shows memory as separate bytes**, not run together.

## 28th December 2026 : version 1.3

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- The mouse's right button is the right one. It was the middle one.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.2

- **The board's green LED flashes while something loads.**
- **The first joystick can have both ports** ("First joystick" in the menu). If there is a second gamepad, each has its own.
- **The debugger's disassembly is in lower case**, but for its hex numbers.

## 25th December 2026

### v1.1

A CD32, more memory for the A500, NTSC, and a directory as a drive.

- **An A500 can have 1MB of chip RAM.** More than 8MB of fast RAM wasn't sensible : a 68EC020 has 24 address lines, and there is no room for it.
- **NTSC**, for both machines.
- **It can be a CD32** : Akiko, a CD as CUE and BIN or ISO with its music, the seven buttons, and the memory that is kept (`../components/akiko.md`). It was worked out from the CD32's own ROM. A mistake that the first tries didn't find : an interrupt that was waiting at a reset stayed on, so it didn't start again after a CD was changed.
- **`/amiga/drive` can be a drive**, on both machines, and they can start from it (`../components/folder.md`). Two mistakes, for the next one who writes such a ROM. A library's function was called with Exec's address in A6, which put the drive in the wrong list and wrote over address 4. Kickstart 1.3 has another way in, so only 3.1 crashed. And AmigaDOS gives `C:Dir` with the lock for `C:`, so what is before the `:` is to be left out, and doesn't mean the root.

### v1.0

It was released, and its repository made public, when its own files had been tried on the PC and the board.

### An A500 as well

Rainbow Islands crashed on the board after a few seconds, and does on FS-UAE's A1200 too : it has no room for a 68020's longer interrupt frames. So the emulator can be an A500 : a 68000, the first chips, 1MB and Kickstart 1.3. The menu's Machine changes it, or `-machine 500`, or `control.py machine 500`. The A1200 does what it did, byte for byte, in 12 programs.

- **Four games that FS-UAE's A500 ran and this didn't** (Double Dragon 2, Midnight Resistance, ET Rugby, 1943) found four differences, which only the A500 has :
    - An address error's frame has the PC of the last word used, and not of the next instruction. Double Dragon 2 makes one on purpose, and looks.
    - An interrupt let through by a write comes one instruction later. Midnight Resistance turns its DMA on in that one.
    - The CIAs are in all of `$A00000`-`$BFFFFF`, and the custom chips in `$C80000`-`$D7FFFF` too. ET Rugby has its CIAs at `$BEE001`.
    - CLR, Scc and MOVE from SR read before they write. 1943 clears the keyboard's interrupt with CLR.
- **DMACONR's zero bit is on as a blit starts**, on both machines.
- **A program that ran off the end of memory crashed the emulator.** Double Dragon 2 did it, as an A500, but an A1200's could have. Now it goes on at the next address, as on a real one.

### The copper wakes in a clock of its own

When a WAIT ends, the copper needs a free clock to wake in, and a bitplane may have it : then it is 2 clocks later. Planes 7 and 8, and super high resolution, now take their clocks from it too. `pictures.py switch` is now the same as FS-UAE's (it was 7,848 pixels different), and `planes`, `late`, `colours`, `windows` and `sprites32` are nearer. `fetch` has 41 more, on the last line of three high resolution bands. 12 programs gave the same picture, memory and sound as before. Not yet tried on the board.

### Instruction times

Copies from memory to memory, and sums done in memory, cost too much. A subroutine called from a loop was charged as if it were never in the cache. The costs now go with FS-UAE's (`times.py`, the cache on, no picture) : copies went from 16% slow to 4%, calls with MOVEM from 24% to 13%, and indexed sums from 18% to 12%. With the cache off, copies are now 17% quick, where they were 7%. The 68020's tests pass. Of 171 games tried in the old version and the new, none went blank that wasn't already. Not yet tried on the board.

### Planes changed inside a fetch

Each plane has its own clock in a fetch, so a change of BPLCON0 inside one moves on the pointers of only those that came. Before, a fetch was all or nothing. FS-UAE's pictures gave the delays : 4 clocks in low resolution and 2 in high. `pictures.py late` went from 54,099 pixels different to 849, and `switch` from 27,760 to 7,848.

### Six games that differed

- **A window whose right is past the end of a line stays open into the next** (AnotherWorld's introduction). Whether it is open is now remembered, as in Lisa, and not worked out for each line.
- The other five fail by themselves : `limits.md`.
- `grab.c` can save FS-UAE's chip RAM (`GRAB_FIND`), to compare with `-dump`.
- The tests run FS-UAE without sound.

### It fits the reference design

`/aux/systems/common/reference.md`, which is about how all of these emulators are built.

- **Kickstart isn't built in.** It is a file, `/roms/amiga/amiga-os-310-a1200.rom` on the SD card. If it isn't there the display says so, and it starts when it is. `control.py roms` sends it, and `getroms.py` finds it on the PC.
- `/amiga/kick.rom`, for another one, is now `/roms/amiga/kick.rom`.
- **No ROM or Workbench is in the repository**, or in any older commit.
- No chip includes the machine's header. What they share is `components/chipset`.
- The framework is the C128's newest.
- A Windows version, `--help` with all of the options, a build for GitHub, `LICENSE` and `NOTICE`.
- More documents : `install.md`, `roms.md`, `todo.md`, and in `development` all but `plans.md`.
- The CPU's test fetches the 68000's tests itself. It had used another project's.

### Games

- Starglider 2 : what the copper did after it was stopped is forgotten.
- Brides of Dracula : a disk is not where it was when its motor starts again.
- A drive for each disk, and one at least. Old loaders want the chip RAM that the others took.
- Extended ADFs.

### Speed

- Playfields, fine lines, HAM and sprites are drawn quicker. Seventeen games keep 50 frames a second on the board, and show every one but for Roadkill's HAM pictures.
- Turbo.

### Everything else

The machine itself, in the order of `plans.md` : the 68020, the chips, floppies, the menu, sound, and hard drives.
