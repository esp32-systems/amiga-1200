# components/lisa : from bitplanes to the display

All of it is on core 1 (on the PC, at the end of each line).

A line comes as a list of changes, each with where the beam was, and the data fetched. It is drawn in stretches with the same settings :

1. Planes to pixels, 8 at a time by a table. Dual playfields are done as two.
2. Sprites, 8 pixels at a time, with their priorities. Collisions are only looked for if something is there to hit.
3. Pixels to colours : 256 of 24 bits, HAM6, HAM8 or half bright.
4. To the display's width, mixing two pixels where it isn't a whole number, and to the display by DMA.

- A line is 1, 2 or 4 pixels for each low resolution one, whichever is the most wanted in it.
- The Amiga's 256 lines become 720, so lines are 2 or 3 deep.
- `readsColours`, `isLow` and the bank are kept on core 0, for programs that read colours back.
