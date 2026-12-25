# components/paula : sound, interrupts and the serial port

| File | |
| --- | --- |
| `audio.c` | The four channels |
| `paula.c` | Interrupts, and the serial port, which has nothing on it |

- **Sound** : each line moves every channel on by 227 clocks, and adds up what it puts out over each sample, so nothing between samples is missed. Then the filters, on core 1.
- **When a channel's DMA stops**, it goes on as if the CPU was feeding it, and stops at a word whose interrupt hasn't been cleared. Games wait for that interrupt.
- **An interrupt reaches the CPU a few clocks after its bit is on.** Populous needs that.
- The disk's DMA is in `floppy`.
