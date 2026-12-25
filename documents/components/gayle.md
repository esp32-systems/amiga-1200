# components/gayle : the hard drives

| File | |
| --- | --- |
| `gayle.c` | Gayle's identity, its interrupt, and the IDE drives' registers |
| `hardfile.c` | HDFs, and making new ones |

An HDF is either all of a drive, beginning with an `RDSK` block, or one partition. A partition is given a cylinder in front that says what it is, which the Amiga can't write to. `scripts/hdf.py` reads both kinds on the PC.
