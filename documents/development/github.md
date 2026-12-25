# GitHub, and putting it on the board

**There is no repository on GitHub yet.** This project has no remote : where it goes is the owner's choice. `source/scripts/flash.py` and this page expect https://github.com/esp32-systems/amiga-1200, as the other systems are there.

`.github/workflows/build.yml` is ready for it. It is the C128's, with the names changed. Its steps have been run by hand on the PC, but never by GitHub. Each time `main` is pushed (unless only `development` or `components` documents changed) it builds :

| | |
| --- | --- |
| `amiga-linux` | The program, and SDL3. Built on Ubuntu 24.04, so for that or newer |
| `amiga-windows` | The program, and SDL3. It is built on Linux, then started on Windows |
| `amiga-board` | One file for the board, `amiga-board.bin` |

Each has the licence and the documents, and none has the ROM.

## Before the first push

- **The history has no ROM or game in it.** It had Kickstart and Workbench until 25th December 2026, when it was written again without them, so every commit has a new number. Look again, to be sure : `git log --all --name-only --format= | grep -iE '\.(rom|adf|adz|hdf|zip)$'` prints nothing.
- **Never push the old one**, `/aux/claude/amiga-with-roms-2026-12-25.git`. It is the repository as it was, with them in.

## A release

**First check that it basically works, on the PC and on the board** (the owner, 25th December 2026), with the commit that is to be released :

1. On the PC, look at the picture each of these leaves. They should be the disk being asked for, and Workbench :

```
build/amiga -headless -speed 0 -frames 700 -screenshot 1.ppm
build/amiga -storage disks/workbench -df0 /wb31-boot.adf -headless -speed 0 -frames 2500 -screenshot 2.ppm
```

2. Run the tests in `tests.md`. Only what is in `../limits.md` may differ.
3. When GitHub has built it, `python3 source/scripts/flash.py` puts its file on the board, if the owner says that the board can be used. Then the same two, with `control.py` : `disk`, `reset`, `shot`, and `cores` for the speed, which should be 50 frames a second.

If all that is right :

```
git tag v1.0
git push origin v1.0
```

That builds them again, and makes a release with all three, the documents and the licence.

**Then test the release's own files**, as they were built again : download all three from it, run the Linux and Windows programs, and put its `.bin` on the board. Write in the release what was checked.

## The board

| | |
| --- | --- |
| `python3 source/scripts/flash.py` | Fetch GitHub's latest, and put it on the board. It needs `gh`, signed in |
| `python3 source/scripts/flash.py amiga-board.bin` | A file |
| `make upload`, in `source/amiga` | Build it here, and send it. Quickest when changing the code |

The SD card isn't touched. The first time, it needs the ROM : `python3 source/scripts/control.py roms`.

## The Windows version, here

`make windows`, in `source/amiga`, makes `build/windows/amiga.exe`. It needs `gcc-mingw-w64-x86-64`. Wine runs it.
