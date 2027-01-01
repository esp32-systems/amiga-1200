# Sources

Where the facts in the emulator came from, and what was copied from where. **No code was copied from any source in the first table** : they were read to find out what the machine does, or run to compare with.

| Source | What it was for |
| --- | --- |
| FS-UAE 3.2.35 | Run, to compare with, by `tests/pictures`, `tests/sound` and `tests/games` |
| Musashi (MIT), `313ebf1` | Downloaded by the CPU's test, and run to compare with. It isn't in the emulator |
| SingleStepTests' 680x0, `e0d5ece` | Downloaded by the CPU's test. The same. It has no licence notice |
| Commodore's *Hardware Reference Manual*, Motorola's *68020 User's Manual* | What the chips and the CPU do |
| MAME 0.289 | Its list of ROMs, to know which Kickstart is which |

Kickstart and Workbench, and where they are from, are in `../roms.md`.

## Code from elsewhere

| Part | From | |
| --- | --- | --- |
| `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `roms`, `network`, `runtime`, `environment`, `flash.py` | The C128, `commodore-128` at `dd5c228` | As they are there, but for names. First copied at `9e6d2cb` |
| `cia` | The same | Changed to the 8520 |
| `control`, `control.py`, `menu.c`, `settings.c`, `input.c`, `getroms.py` | The same | Changed for the Amiga |
| `cpu68020` | `sinclair-ql`'s `cpu68k` | Its opcode map, generator, disassembler and debugger. Mostly written again for the 68020, and for speed |
| `cpu68020/test/convert.py` | The same | As it is there |

These have parts that others wrote :

| | |
| --- | --- |
| `source/shared/systems/display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `source/shared/systems/common/src/font.c`, `cpu68020/debugger/debugger_font.c` | The font, from the Neo6502 firmware, MIT |
| `source/shared/systems/storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

## The licence

**MIT** (`LICENSE`), with the parts by others in `NOTICE`. The C128 is GPL as its keyboard, 6502 and VIC-II have code from xemu. None of those three is here : its keyboard is in `components/c128`, and `source/shared/systems/keyboard`, which is here, is only the framework's.

## Compared with the other systems' parts

On 25th December 2026, against commodore-128, commodore-65, commander-x16, spectrum-next, aquarius-plus, atariste and the QL.

| Part | The best | |
| --- | --- | --- |
| The framework | The C128's | It is the newest. The C65's and the Atari ST's are the same |
| `runtime/source/render.c` | **This one** | It stops with a message if a display row is taken and never given back. On the board that stops everything for ever, and the PC didn't show it (Deluxe Galaga). The others don't have it. It is one flag, and could be copied to them |
| `cia` | This one, here | The C128's has only had its comments changed since. The 8520 needs its own time of day |
| `cpu68020` | This one, here | The Atari ST's and the QL's is a 68000, and was slower when it was measured on the board. The 68000's own timing isn't in this one, so it isn't better for them |
| The debugger | This one, here | It knows the 68020 |

The other systems weren't changed, as each is its own. Nothing was put in their `todo.md`.
