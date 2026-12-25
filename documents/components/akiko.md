# components/akiko : what a CD32 has more

| File | |
| --- | --- |
| `akiko.c` | Its registers at `$B80000` : its identity, pixels to planes, and the 1K that is kept |
| `drive.c` | The CD drive's commands and replies, sectors into memory, and music on its way to core 1 |
| `disc.c` | CUE, BIN and ISO files, and reading ahead |

There is no document of Akiko from Commodore. This was worked out from the CD32's own `cd.device`, in its extended ROM. What was found is at the top of `drive.c`.

- **Two rings of 256 bytes** in memory carry commands and replies. The driver only believes that music plays if the reply to the play command itself says so (`$0A`). Said a moment later, it waits for ever.
- **Sectors** are put in one of 16 places of 4K. If none is free, the drive waits.
- **On the board a task on core 1 reads ahead** (32 sectors), so that the Amiga never waits for the card.
- **Music** goes to a ring, and `AKIMix` adds it to Paula's on core 1, stretched from 44,100 samples a second to what the sound output has.
- **The kept memory** is a 24C08, two wires in bits 31 and 30 of `$30`. The file is written a second after the last change.
- **The pad** is in `components/amiga` (`CTRClock`), as it is the joystick port that does it.
- **The ROM is one file of 1MB** : Kickstart, then the extended one, which goes at `$E00000`.

## Making a CD that starts

`source/tests/files/makecd.py`. The CD32's file system wants :

- `CDTV` as the volume's system, and names in order whatever their case. The path table's names have to be in capitals.
- At byte 884 of the volume, `TM`, the length 20, and five longs. The second is the sector of the trademark file. Its first 2048 bytes have to be the same as one of two in the ROM, or the CD isn't started. Those files are Commodore's, so none is here : it has to come from a CD.
