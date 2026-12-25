# What has been tested

## The 68020 (25th December 2026)

`make test` and `make single` in `source/components/cpu68020/test`.

| Test | Result |
|---|---|
| Random programs against Musashi's 68EC020, all of memory and the registers compared after each instruction | 10 million instructions, every handler tried. One differs, below |
| The QL project's 68000 tests (SingleStepTests), for what is the same on both | 746,649 passed, none failed. 253,411 don't apply |
| Frames, tracing, the three stacks, control registers, odd addresses, from Motorola's manual | 108 of 108 |
| The disassembler against Musashi's : lengths and names | 2,842,500 of 2,842,500 |
| The board against the PC : a sum of the registers after each of 599,350 random instructions | The same, 778DDB0B |

**Where ours and Musashi differ, and ours is kept :**

- PACK and UNPK in memory : Musashi's bytes are the wrong way round.
- CAS2.W : only the low word of a register changes. With one register for both, it gets the first operand.
- CHK2 and CMP2 : the bounds can be signed or unsigned, and all of an address register is compared.
- DIVS.W of $80000000 by -1 overflows.
- MOVEM to -(An) with An in the list stores it already decremented.
- BFFFO of a register adds to the whole offset.
- RTE of a bad frame pushes the address of the RTE. Musashi doesn't know the frames 9, A and B.
- LINK.L whose push lands on its own displacement : ours had read it already. (The one in 10 million.)

**Not as a real one :** CALLM and RTM are illegal. The PC's top byte isn't kept. The word at the PC is read when it is wanted, so a program that changes the instructions just ahead of itself sees the change.

**Faults found by these :** RTE took frames 3 and 8, which aren't a 68020's. T0 tracing was missing. On the board, a write to anything but chip RAM went to a wrong address, as the assembler's `call t0` uses t1 when it goes far.
