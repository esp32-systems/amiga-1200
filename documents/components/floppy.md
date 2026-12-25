# components/floppy : the drives

| File | |
| --- | --- |
| `floppy.c` | The drives' signals, MFM, and Paula's disk DMA |
| `files.c` | ADF, ADZ and ZIP files, and keeping what is written |
| `inflate.c` | Unpacking |
| `test/` | Every track, by a coder and decoder in Python |

A disk is kept as an ADF, and the track under the head as the MFM a drive would give, a byte at a time. What is written is made back into sectors when the writing ends.

**Extended ADFs** (`UAE--ADF` and `UAE-1ADF`) have tracks of the game's own kind, kept as MFM. Turrican 3 is one. They can't be written.
