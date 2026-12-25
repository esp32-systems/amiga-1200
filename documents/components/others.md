# The rest

From `c128`, with small changes : `display`, `keyboard`, `hid`, `usb`, `storage`, `sound`, `network`, `common` and `control`. `source/runtime` stands in for the board on the PC, with SDL3.

- `source/amiga/main.c` has the options and the main loop, `input.c` the special keys, mouse and joysticks, `menu.c` the menu, and `settings.c` what is kept.
- `control` answers `scripts/control.py`, by USB or by TCP.
- A new library file goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.

## Tests

| | |
| --- | --- |
| `tests/pictures/pictures.py` | Pictures, beside FS-UAE's. `board.py` runs them on the board |
| `tests/pictures/times.py`, `turbo.py` | How long things take, beside FS-UAE's, and with turbo |
| `tests/sound/notes.py`, `music.py` | Notes, and games' tunes |
| `tests/games/games.py` | Some games, pressing the same things in ours and FS-UAE |
| `tests/games/sweep.py` | Every game, or every Nth : which crash, or show nothing |
| `tests/games/onboard.py` | Play on the board by a list, and measure |
| `tests/sanity` | The first measurements of the board |
