# The rest

From the C128 : `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `roms` and `network`, each exactly as it is there, so that they can be compared. `control` is changed for the Amiga. `source/runtime` stands in for the board on the PC, with SDL3.

- What all the emulators share (the display, USB, storage, network and so on) is a submodule, `source/shared`, from https://github.com/esp32-systems/components. Clone with `--recurse-submodules`, or the build fetches it. A part in `source/components` is used before one that is there.
- `source/amiga/main.c` has the options and the main loop, `input.c` the special keys, mouse and joysticks, `menu.c` the menu, and `settings.c` what is kept.
- `control` answers `scripts/control.py`, by USB or by TCP.
- A new library file goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.
- `roms` loads Kickstart from the storage, and lists it on the display if it isn't there. `main.c` has the name and size, and looks for `kick.rom` first.
- `network` is only there for `control.py network`. The Amiga has nothing that uses it, and `main.c` doesn't start it.

The tests are in `../development/tests.md`.
