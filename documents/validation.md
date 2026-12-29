# Programs that were tried

Programs from outside, on the PC unless it says the board. Tests of the emulator's own parts are in `development/tests.md`, and the board's speeds in `limits.md`. As of 25th December 2026.

| Program | What was seen |
| --- | --- |
| Workbench 3.1 | Starts from a disk and from a hard drive, on both. A drawer opened by the mouse, menus, and typing at the CLI |
| Workbench 1.3 | Starts on the A500 too. A copy of it writes a file, which is there after starting again |
| Paradroid 90 | Played, with a joystick, and with the arrow keys as one. In play on the board |
| Defender of the Crown | Played with the mouse, to the map. The same on the board |
| Pinball Dreams | At a table, on the board |
| Populous, Project-X, Super Stardust AGA, Breathless AGA, Aladdin AGA | In play, on both |
| Pinball Illusions AGA | At a table, on the board |
| Dungeon Master II AGA | In the dungeon, from its hard drive image, on the board |
| Banshee, Chaos Engine, Civilization, Diggers, Guardian, Roadkill (all AGA) | Past their first screens on the board |
| Rise of the Dragon, Dune II, Colonization | Start from hard drive images. Most need a Workbench as the other drive, as they have no commands of their own |
| Rainbow Islands | As an A500 : the owner finished the first level on the board, and four games were played to their end on the PC. As an A1200 it crashes (`limits.md`) |
| A USB gamepad, keyboard and mouse | Work on the board (the owner, 25th December 2026). The gamepad is a cheap SNES type |
| UFO | Starts, on the PC and the board |
| A whole hard drive, of two partitions | Workbench starts from it and shows both, on the PC and the board |
| `kick.rom` | Kickstart 1.3 and 3.0 start as an A1200, on the PC and the board |

## The whole collection

`source/tests/games/sweep.py` starts every game in the collection, about 1,890, presses keys, buttons and the mouse, and keeps pictures. **None has crashed the emulator.** Those with nothing on the screen at the end were run beside FS-UAE, set up as an A1200 and pressed the same.

**Of 129 that ended blank at first, 59 now run**, by what is below. The other 70 were looked at beside FS-UAE. In the first comparison FS-UAE had four drives with every game, as ours had, and each drive takes chip RAM that old loaders need : those results were wrong and it was done again with a drive for each disk. Most of the 70 do the same in both. These do not, or are not certain :

- **Dream Zone, Chambers of Shaolin, Clystron, Panza Kick Boxing and Future Basket** differ from FS-UAE, or did. Each was followed to its cause, which is in the game : `limits.md`, "Games that fail by themselves".
- **AnotherWorld** lost the left of its introduction : its window's right is past the end of a line, so on an Amiga it is never shut. That was a fault here, and is mended. `pictures.py stays` compares such windows, and the last place that shuts one ($1C7) is FS-UAE's too.

**The 70 were tried as an A500 too.** 37 run. The others were put beside FS-UAE's A500, and do the same : most wait at a menu for a key that isn't pressed. Body Blows Galactic needs 1MB of chip RAM, and fails in both.

**309 more ended on a picture that did not change**, and were put beside FS-UAE too, the least alike first. Nine of the 13 sheets were looked at (the other four are of the most alike). Nearly all are the same : a menu, a language to choose, a disk to put in, or the Workbench. The differences :

- **Starglider 2, Brides of Dracula** : mistakes here, now put right (below).
- **Garfield's Winter Tail** was at its menu, and starts with the fire button.
- Dragonslayer, Battle Command, Midwinter and Predator get further here than in FS-UAE, and Gem'x and Space Assault show text that it does not.

**The whole collection again, with one drive for each disk** (60 seconds each, all but the Starglider 2 correction in) : 1,895 started, 1,352 run, 390 end on a still picture, 96 blank, 55 have no ADF, 2 can't be read. None crashed. 30 of the 96 were not among the 70 before :

- 10 were still loading, and run when given 90 seconds. (The first sweep gave them that.)
- 20 are blank at 90 seconds. Beside FS-UAE they are the same or fail there too, but for Geisha, which goes past its first screen here. Two of them (Ork, Gobliiins 2) are not blank, but text in one colour.
- **Kick Off** is black with one drive, here and in FS-UAE, and runs here with two (`drives 2`).

## Mistakes it found

| What | Seen in |
| --- | --- |
| DF0 must say what it is when its motor is off, which looks like "ready" | Bobs Bad Day |
| A drive that is chosen just as the motor signal goes off is on | Bobs Bad Day |
| The copper is done a line at a time, ahead of the CPU. When the CPU stops it, what it did later in that line must be forgotten : Kickstart's empty window had replaced the program's | Starglider 2 |
| A disk is somewhere else in its turn each time its motor starts. It had been where it stopped, and a loader's tries (203.2ms each) kept time with it (202.7ms), and missed the index hole for 20 seconds on one track | Brides of Dracula |
| The custom chips are at all of $DFxxxx, not only $DFF000 | Dennis, which uses $DF009C |
| A display window whose right comes before its left never shuts | Dragon Wars, Arnhem, Omniplay Basketball |
| Reading COPJMP jumps, as writing it does | Innocent Until Caught |
| Extended ADFs | Some with their own kind of track |

**Games made of loose files**, from the directory drive with Workbench 3.1, on the PC, 25th December 2026. Charly The Merc, FaYoh, Battle Othello and Revenge get to their own screens. Doom gets to its list of screen modes, and both of James Bond's to a question about the display. Battle Duel wants a font from Workbench's Fonts disk. Battle Craft fails with 80000020, and does the same in FS-UAE. None were played.

**The number of drives matters.** The test had always fitted four, and Kickstart gives each one some chip RAM. Old loaders go to a fixed place, which is then in use. 33 of the 129 were only this. So there is now one drive, and any other that has a disk in when the machine is reset.

**Ten that looked broken as an A1200, or when keys were pressed too soon**, were tried again on 29th December 2026, as an A500 (`-machine 500`), on the PC :

| Game | As an A500 | As an A1200 |
| --- | --- | --- |
| Kick Off, Kick Off 2, Speedball, Rolling Thunder, Lotus Esprit Turbo Challenge, Supercars 2, Jumping Jackson | Got into play | Speedball gets to its menu, and Kick Off 2 to its title. Jumping Jackson waits for the mouse, and wasn't taken further. Rolling Thunder's picture is garbled, and Lotus and Supercars 2 stay blank : FS-UAE's are the same. Kick Off crashes |
| X-Out | To its shop. Its title wants the left mouse button | To its title |
| Armalyte - The Final Run | To its title and high scores. The crackers' menu is worked by the mouse, and the page of keys after it wants both mouse buttons at once | A Guru, and in FS-UAE |
| Supercars | To its sales office, since the 68000 was mended | Crashes, and in FS-UAE |

Supercars' disks have a virus on them (Byte Bandit). It writes itself to a disk that is in a drive, and this emulator keeps what is written. So don't have a disk that matters in another drive.

**So a result with the wrong set-up was called the game's fault.** Several had been put down as failing in both emulators, when it was only that both had been run that way, or that a fault was still there : Alpha Wave, Centurion, Seven Cities of Gold, Gotcha, Cybernoid, Saint Dragon, Spirit of Excalibur, Ninja Mission, Jinks and Phobia. All of these run.

## Games not at fault, and not ours

- Deluxe Galaga AGA (Vigdal) has a broken picture, and so has Monster Grand Slam. Both do in FS-UAE.
- Worms - The Directors Cut starts again while loading on a stock A1200, in both. With 4MB of fast RAM it gets to its menu.
- Galaga Deluxe stops at a virus checker's warning, in both.
- Soccer Kid shows green rubbish and then nothing, in both.
- Breathless's floppies have a menu before the game : Escape goes on from it. Its first question is answered with OK.
