# ROMs

The Amiga needs one : Kickstart 3.1, for the A1200. To be an A500 as well, it needs Kickstart 1.3, and to be a CD32 it needs that machine's. They aren't in the repository, or built in.

## Where it goes

**`/systems/roms/amiga-1200/` on the SD card**, with the name `amiga-os-310-a1200.rom`. Make the two directories, and put it there. There is nothing to build.

- If it is missing, or is the wrong size, the display says so. The Amiga starts by itself when it is there.
- Or fetch it on the PC (below), and send it to a board that is running, even one that is waiting for it : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/amiga-1200/` in that. If it isn't there, `build/roms/amiga-1200/`, beside the program, is looked in. That is where `getroms.py` puts it.

## What is needed

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `amiga-os-310-a1200.rom` | 524288 | Kickstart 3.1, 40.068, for the A1200 | `6d43840d4099a74170ea0f0425b6257c3891ebcaa39c4d1840075a9ab22b5707` |
| `amiga-os-130.rom` | 262144 | Kickstart 1.3, 34.5. Only for the A500 | `ee05862d8102a08436ac4056da7d549db31625c7d47b24dfb7b3c9a5c113ca53` |
| `amiga-cd32.rom` | 1048576 | A CD32's Kickstart 3.1, 40.060, and then its extended ROM. Only for the CD32 | `86c0f5e5db58da97c5d5e3df1767f0e317743ce8d68acf3feb4e40ff742b128f` |

The first one's name is Amiga Forever's. Its SHA-1 is `e21545723fe8374e91342617604f1b3d703094f1`, which is also what FS-UAE's documents give for the file of that name (https://fs-uae.net/docs/kickstart-roms/, looked at on 25th December 2026). It was not compared with a copy bought from there.

The CD32's is what its one chip has (391640-03). Many have it as two files of 512K, and `getroms.py` (below) joins them.

### Another one instead

If there is a `/systems/roms/amiga-1200/kick.rom`, it is used for the A1200, and the usual one isn't needed. It can be 512K or 256K. These start, on the PC :

| | Bytes | SHA-256 |
| --- | --- | --- |
| Kickstart 3.0, 39.106, for the A1200 | 524288 | `293beea59d7de4caab3e07223d66e844ad5268eb06a04f405b523a0a1543d64c` |
| Kickstart 1.3, 34.5, for the A500 | 262144 | `ee05862d8102a08436ac4056da7d549db31625c7d47b24dfb7b3c9a5c113ca53` |

## Getting it

There is no project of the Amiga's own that gives it away.

- **Amiga Forever**, sold by Cloanto, https://www.amigaforever.com/, is a licensed product with the Kickstart ROMs in it. **Some editions' ROMs are encoded**, with a `rom.key` beside them : those are 11 bytes longer, and can't be used here. Cloanto says that the Plus Edition's aren't (https://cloanto.com/kb/16-128). It hasn't been bought or tried here.
- **Your own A1200** : read from its two chips.

To find it in any directory, whatever it is called there, check its SHA-256, and copy it to `build/roms/amiga-1200` :

```
python3 source/scripts/getroms.py /path/to/its/directory
```

## Workbench

It isn't needed to start, or by most games. Its disks are ordinary ADFs, and go anywhere on the SD card. They are Commodore's too, and are in Amiga Forever.

## May they be published?

No. Kickstart and Workbench are Commodore's, and their owners sell them.

## Checking

```
sha256sum <file>
```

## The copies used here

In `roms/` and `disks/workbench/`, which git ignores. They are from the owner's downloads, on 24th December 2026.

| File | What it was called | CRC32 |
| --- | --- | --- |
| `kick31-a1200.rom` | Kickstart 3.1 (40.068) (A1200) (Commodore) (1993) | `1483a091` |
| `kick30-a1200.rom` | Kickstart 3.0 (39.106) (A1200) (Commodore) (1992) | `6c9b07d2` |
| `kick13-a500.rom` | Kickstart 1.3 (34.5) (A500-A2500-A3000-CDTV) (Commodore) (1987)[!] | `c4f0f55f` |
| `wb31-boot.adf` | Workbench 3.1 (40.42) - Boot (Commodore) (1994) [m5] | `9b259bcd` |
| `wb31-extras.adf` | Workbench 3.1 (40.42) - Extras (Commodore) (1994) [m3] | `786a7c59` |
| `wb31-fonts.adf` | Workbench 3.1 (40.42) - Fonts (Commodore) (1994) | `67e32c01` |
| `wb31-install.adf` | Workbench 3.1 (40.42) - Install (Commodore) (1994) | `da0e1a57` |
| `wb30-boot.adf` | Workbench 3.0 (39.29) - Boot (Commodore) (1992) | `33d16c08` |
| `wb30-extras.adf` | Workbench 3.0 (39.29) - Extras (Commodore) (1992) | `655e1138` |
| `wb30-fonts.adf` | Workbench 3.0 (39.29) - Fonts (Commodore) (1992) [m] | `d7364bb4` |
| `wb30-install.adf` | Workbench 3.0 (39.29) - Install (Commodore) (1992) | `6fa2d2b4` |
| `wb30-locale.adf` | Workbench 3.0 (39.29) - Locale (Commodore) (1992) | `d977335f` |
| `wb13-boot.adf` | Workbench 1.3 (34.20) - Boot (Commodore) (1988) | `6b3bc3b2` |
| `wb13-extras.adf` | Workbench 1.3.2 (34.28) - Extras (Commodore) (1988) | `e9354eaf` |

- **3.1 Boot** : `[m5]` starts, and has every file. `[m5] [b]` has the same files but doesn't start. `[m2]` had things added.
- **3.1 Extras** : `[m3]` and `[m4]` have the same files. `[m]` and `[m2]` lack seven tools, MEmacs among them.
- **3.0 Fonts** : `[m]` has the same files as 3.1's. The others had fonts added.
- **1.3 Extras** is from 1.3.2, as the 1.3 one has a bad block (in BasicDemos/ConvertFD).
- **Not here** : the Storage disks of 3.0 and 3.1, and 3.1's Locale. Installing to a hard drive may ask for them.
