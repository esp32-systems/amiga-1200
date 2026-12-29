# Limits, and what was measured

What it doesn't do, what differs, and how fast it is. As of 25th December 2026.

## What it doesn't have

- **A 68020's cache as it really is.** Only its speed is there, roughly.
- **A floating point unit or an MMU.** An A1200 has neither.
- **PCMCIA, the serial and parallel ports, and light pens.** Programs find them there with nothing connected.
- **DMS and IPF disks, and RP2 files.** 45 DMS and 6 IPF are in the collection. ADF, ADZ, ZIPs of them, and extended ADFs (read only) are what it knows.
- **LHA and LZX files.** Games as loose files work from the directory drive, once they are unpacked.
- **Of a CD32** : CD+G pictures and the rest of the subcode, the MPEG cartridge, and CDs as CCD, CHD, NRG or MP3. The kept memory is 1K, as in a real one.
- **Encoded ROMs**, as some editions of Amiga Forever have (`roms.md`).

## Where it differs from a real A1200

- **Nearly right in time, not cycle exact.** On average programs take what they do in FS-UAE's A1200, but some kinds are 20 to 30% out, and more under a heavy picture (`todo.md`).
- **A blit is finished as soon as it starts**, though it stays busy for its proper time. A program that changes what is being copied meanwhile would see a difference.
- **Changing BPLCON0 in the middle of a line's fetch** is right at every clock in low resolution, but can be one fetch out in high (`todo.md`). Changing BPLCON1 there is one pixel from FS-UAE.
- **The directory drive** isn't a disk with blocks, so programs that repair or format disks can't use it. Links and record locking aren't there, a program isn't told when a file changes, and it never says it has more than 2GB. If the power goes while a `.amiga` file is being written, the comments and protection in that directory can be lost, but not the files.
- **A CD is never slow to find its place**, and has no errors. A search takes 0.1 seconds.
- **The picture is 256 lines**, from line 44 (240 from line 24 for NTSC), and the usual width with some border. More overscan than that isn't seen.
- **A 68000's address error, for data at an odd address, may keep a PC that is 2 or 4 bytes less than a real one's.** It is as SingleStepTests has it, and FS-UAE's is that much more.
- **Turbo makes only the 68020 faster.** A program that times itself by counting instructions goes wrong with it.
- **60Hz displays** show one frame in five twice, so scrolling judders. "Display" in the menu makes it 50Hz, if the monitor can.
- **The board's sound socket is mono.**

## Games that fail by themselves

These have faults of their own, mostly put there by whoever cracked them, and depend on luck or on an older Kickstart. Each was followed in both emulators.

- **Rainbow Islands** : its stack for interrupts is just above its variables. An A1200's processor pushes 8 bytes for an interrupt where a 68000 pushes 6, and that is enough to write over an address it jumps to. A red screen after a few seconds, in FS-UAE's A1200 too. It works as an A500.
- **Dream Zone** : a task of its music has too small a stack for Kickstart 3.1's audio device, and writes over whatever is below. It failed 2 times in 8 in FS-UAE. Here it fails 46 times in 48 with the drive at 8 times, and about half the time at 1, 2 and 4. So use one of those, and try again.
- **Chambers of Shaolin** : it returns to an address it never kept, and gets through if what is left in memory happens to be an illegal instruction. It did 35 times in 48 here. Try again.
- **Clystron** : its introduction closes the Shell's window without asking. If the console is just then about to use it, everything waits for ever. With the drive at 1 and 8 times it does that here, and at 2 and 4 it works, though the screen is black for over a minute and a half. FS-UAE didn't fail in 8 tries. Here it depends on the line of the picture on which it closes the window, but it isn't proved that FS-UAE could fail too.
- **Panza Kick Boxing** : its introduction clears part of Kickstart's own memory, and stops. FS-UAE stops at the same place.
- **Future Basket** : it crashes after its introduction, in FS-UAE too.
- **Ghouls and Ghosts** : it looks for a track of the original disk that starts with $4124, which isn't ordinary data. An ADF can't hold it, and the copy that was tried still looks. It stops with a Guru, and does the same in FS-UAE.

## Games on the board

Thirteen of these were measured again after the chips' shared header and the ROM as a file (Paradroid 90, Project-X, Super Stardust, Pinball Dreams, Deluxe Galaga, Aladdin, Banshee, Roadkill, Chaos Engine, Guardian, Civilization, Diggers and Breathless), and all kept 49.9 to 50 frames, with at most 84% of core 0. Rainbow Islands, as an A500, keeps 50 with 71%. Populous, Defender of the Crown, UFO, and Pinball Illusions from its introduction to a table (28 times), were measured with v1.0's code : none was below 49.9. UFO's introduction is the busiest, at 91% of core 0.

At a stock A1200's speed, on 25th December 2026, by `tests/games/onboard.py`. Core 0 is the Amiga, and core 1 the picture. Frames are those the Amiga did, and those that were shown.

| Game | Where | Frames | Shown | Core 0 | Drawing, of core 1 |
| --- | --- | --- | --- | --- | --- |
| Paradroid 90 | In play | 50.0 | 50.0 | 76% | 51% |
| Defender of the Crown | The map, giving orders | 50.0 | 50.0 | 74% | 53% |
| Pinball Dreams | A table (Ignition) | 50.0 | 50.0 | 74% | 66% |
| Populous | In play | 50.0 | 50.0 | 74-78% | 46-50% |
| Project-X | In play | 50.0 | 50.0 | 76-87% | 26-65% |
| Deluxe Galaga AGA | In play (its picture is broken, in FS-UAE too) | 50.0 | 50.0 | 80% | 76% |
| Pinball Illusions AGA | A table (Law 'n Justice) | 49.9 | 49.9 | 91% | 59% |
| Super Stardust AGA | In play | 50.0 | 50.0 | 84-85% | 69-76% |
| Dungeon Master II AGA | In the dungeon, from its hard drive image | 50.0 | 50.0 | 78% | 53% |
| Breathless AGA | In play, 3D | 50.0 | 50.0 | 81% | 69% |
| Banshee AGA | Pressed through to play | 50.0 | 50.0 | 80-89% | 71-81% |
| Aladdin AGA | In play | 49.9 | 49.9 | 92-93% | 82-83% |
| Roadkill AGA | Its HAM pictures | 50.0 | **25-29** | 70-73% | 49-52% |
| Roadkill AGA | After them | 50.0 | 50.0 | 76% | 59% |
| Chaos Engine AGA | Pressed through to play | 50.0 | 50.0 | 73-77% | 49-54% |
| Diggers AGA | Pressed through | 50.0 | 50.0 | 71% | 47% |
| Guardian AGA | Pressed through | 50.0 | 50.0 | 75% | 51% |
| Mean Arenas, as a CD32 | Pressed through | 50.0 | 50.0 | 76% | 55% |
| Chaos Engine, as a CD32 | Choosing players | 50.0 | 50.0 | 80% | 61% |
| Nigel Mansell, as a CD32 | Choosing a race | 49.9 | 49.9 | 86% | 46% |
| Defender of the Crown 2, as a CD32 | Its introduction | 50.0 | 50.0 | 70-72% | 51% |
| Guardian CD32, by WHDLoad, 8MB of fast RAM | In its demonstration | 49.9 | 49.1 | 88% | 67% |
| Civilization AGA | Pressed through | 50.0 | 50.0 | 72% | 66% |

**So all seventeen run at full speed, and all but Roadkill's HAM pictures show every frame.** (The first ten were measured before the drawing was made quicker again.) The A1200's own frame rate in 3D is what it was : Breathless is as slow as on a real one.

- **Dropped frames** were seen in one place, a part of Pinball Illusions' introduction (37 shown of 50). The Amiga itself kept its speed. That was before HAM pictures were made quicker. Tried again since, it showed all 50, but only one unchanging screen was measured, so that part has still to be.
- **Roadkill** needs 19.6ms of core 1 for a drawn frame of HAM. That is just too near the 20 there are, so every other one is dropped.
- **The processor's decoding table (128K) is in slow memory.** There is no room for it inside the chip with everything else. All the figures here are with it there, and the board says so as it starts. A 34K one inside the chip, that decodes in two steps, was tried on 26th December 2026 and was no quicker : 75.9% of core 0 asking for a disk (75.3% with this one), and 72.1% in Workbench (71.9%).
- **Turbo** : Breathless keeps 50 frames at twice the processor's speed (28MHz, 92% of core 0). At four times it gets 51MHz and 45 frames a second, with 22 shown.

## The first measurements : what the board can do

Measured by `source/tests/sanity` on the Olimex ESP32-P4-PC (360MHz, chip revision 1.3) on 25th December 2026. The second level cache is 256K.

**The answer : an A1200 at full speed fits.** Ordinary programs are green (under 60% of core 0). A short loop in registers, with nothing else, is amber (69%). The one thing over the limit is a full screen of HAM8 in high resolution, on core 1.

### The processor

"Times an A1200" is the 68020's own cycles done, against 14.19 million a second.

| Program | Times an A1200 | Stopped at each line, share of core 0 |
|---|---|---|
| Short loop, all in registers | 1.82 | 55% |
| Ordinary code, with subroutines | 7.6 | 13% |
| Copying chip RAM | 6.1 | 16% |
| Multiplying, as 3D does | 7.4 | 14% |
| 200K of code with no loops | 6.9 | 15% |

The short loop is the worst case because a real 68020 does those in 2 or 3 cycles each, from its cache.

### The blitter

If it never stopped : 3% of core 0 clearing, 4% copying with a shift, 13% with all its sources.

### All at once, for a second

| Program and screen | Core 0 | Core 1, for each line drawn (limit 78us) |
|---|---|---|
| Ordinary, 5 planes low resolution | 26% | 28us, and sound 2.2us |
| Ordinary, 8 planes high resolution | 23% | 58us, and 2.1us |
| Ordinary, HAM8 high resolution | 22% | 78us, and 2.1us |
| No loops, 8 planes high resolution | 28% | 67us, and 2.3us |
| Short loop, 8 planes high resolution | 69% | 57us, and 2.0us |

The copper, sprites, the chips' registers and interrupts aren't in these yet. 78us is for a line of the 256 shown : there are 313 of 64us in a frame.

### What was tried

- **A 256K second level cache, not 128K.** Copying went from 4.2 to 6.1 times, code with no loops from 5.3 to 6.9, and the slowest 8 plane line from 85us to 67us. It takes 130K of the internal RAM, and leaves 177K. 512K can't fit.
- **The 205 busiest instructions in internal RAM.** At most 5% faster, for 36K. Not kept.
- **The PC and the board agree**, by a sum of all the RAM and registers after each program.

**Future Wars, one cracked copy, can restart the A500** as its introduction starts. That is the copy's fault : its interrupt calls a routine that isn't on the disk, so it crashes if one comes before the introduction is left. FS-UAE hasn't been seen to do it, but its timing was different.
