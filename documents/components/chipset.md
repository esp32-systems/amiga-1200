# components/chipset : what the chips share

Only a header, `chipset_module.h`. It has the bus that joins Alice, Lisa, Paula and Gayle, so that none of them has to include the machine's own header.

| | |
| --- | --- |
| `bus` | Chip RAM, when each event is due, and when the present line began |
| `BUSTime()`, `BUSBeam()` | Now, in colour clocks, and how far into the line |
| `BUSSchedule()` | When a chip is next to be called |
| `BUSSetCosts()` | Tells the machine that chip RAM is more or less busy |
| `BUSSetIRQ()`, `BUSPortsChanged()` | To the CPU, and to Paula |
| `CTRReadPort()` and the like | The sockets on the back, which are read by way of Alice and Paula |

There is no code. The functions are in `components/amiga`, and a chip's own test has small ones of its own instead.

**The chips do include each other's headers.** They are one set, and a real Alice and Paula are joined by more than the bus : the disk's data goes from the drive to Paula, and is allowed by Alice's DMA. Where a chip is only told something by a drive it uses a function that the machine has, as `FLPIndexHole()` is.
