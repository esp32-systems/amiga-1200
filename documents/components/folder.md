# components/folder : a directory as a drive

| File | |
| --- | --- |
| `rom/folder.asm` | The board's ROM, in 68000 code. `make` there writes `src/folder_rom.c`. It needs `asl` |
| `folder.c` | The board's registers, and AmigaDOS's packets |
| `folder_names.c` | Names on a FAT card, and the `.amiga` files |

The board is 64K, found by autoconfig after any fast RAM. Kickstart copies its ROM to RAM and calls it. That adds the drive SD0, whose process waits for packets. It writes the address of each to the board, and `folder.c` answers by reading and writing the Amiga's memory, before the next instruction. So the 68000 code is small, and all the rest is C.

- **The registers** are at `$8000` in the board. They are listed at the top of both `folder.asm` and `folder.c`, and have to be the same.
- **Locks' memory** has to come from the Amiga. The process always has one ready, and is told when it was used, and when one is to be given back.
- **On the board a task on core 1 does the packets**, and the process asks again until it has finished. When core 0 did them, copying many small files took it down to 18 to 37 frames a second. The storage functions have a lock for this (`FSLOCK`).
- **`.amiga`** is written when nothing has been asked for 0.3 seconds, or another directory's is wanted.
- **Reading and writing** are 4K at a time. After each the process counts for about 2ms and asks again, so that everything else goes on.
- **Files** : only five are open on the storage at once. The rest are opened again when they are wanted.
- **Reset** forgets everything, and closes the files.
- **To see the packets**, define `FOLDER_LOG` in `folder.c`.

`source/tests/files/directory.py` tests it.
