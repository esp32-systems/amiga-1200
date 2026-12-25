# components/alice : the beam, DMA, copper and blitter

| File | |
| --- | --- |
| `alice.c` | The registers, the beam, and what bitplanes and sprites fetch |
| `copper.c` | The copper |
| `blitter.c` | The blitter |
| `test/` | Random blits against a plain blitter that does each bit on its own |

- **Bitplanes** are fetched by the line, in stretches between the changes that matter, for every FMODE. A change of BPLCON0 inside a fetch is done plane by plane, as each has its own clock in it.
- **The copper runs ahead of the CPU in its line.** What it changes in the picture goes to Lisa with where it was. It waits for the CPU only before a write that a program could notice. If its DMA is off, a jump waits for the DMA to come on. Reading COPJMP jumps too.
- **A blit is done at once**, and is then busy for as long as a real one takes. There are quick loops for the usual kinds : clearing, copying, and cookie cuts.
