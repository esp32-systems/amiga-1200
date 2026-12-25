#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      memory.py
#       Purpose :   What is where in an A500's memory, beside FS-UAE's.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
import os
import pictures as P
from PIL import Image
PLACES = "001800 041800 081800 101800 181800 1FF800 201800 C01800 C81800 D01800 D81800 A01800 E01800 F01800".split()
PORTS = "VPOSR DENISEID DSKBYTR C81004 D81004 DA8000 DE1004 DD1004 DC1004 D71004 C71004 DF1004 DE007C C8007C E00000 F00000 FC0000 before DMAoff DMAon stopped".split()
def Read(im,where): return [ int("".join("1" if im[where(32 + b * 2 + 1,n * 4 + 1)][0] > 100 else "0" for b in range(16)),2) for n in range(64) ]
os.makedirs(P.OUT,exist_ok = True)
new,rom = (os.path.join(P.OUT,n) for n in ("memory.new","memory.rom"))
P.Assemble("memory.asm",new)
data = open(new,"rb").read().ljust(0x80000,b"\0")
if not os.path.exists(rom) or open(rom,"rb").read() != data: open(rom,"wb").write(data)
P.SCENES.clear()
theirs = Read(P.Theirs("memory",rom,__import__("os").environ.get("M","A500")).load(),lambda x,y : (x + P.SHIFT[0],y * 2 + P.SHIFT[1]))
ours = Read(P.Ours("memory",rom,[ "-machine","500" ]).load(),lambda x,y : (112 + (x >> 1) * 3 + (x & 1) * 2,y * 45 // 16 + 1))
print("{0:<10}{1:>8}{2:>8}".format("","Ours","FS-UAE"))
for i,n in enumerate(PLACES + PORTS):
    says = lambda v : (PLACES[v - 0x1001] if i < len(PLACES) and 0x1001 <= v <= 0x1000 + len(PLACES) else "{0:04X}".format(v))
    print("{0:<10}{1:>8}{2:>8}{3}".format(n,says(ours[i]),says(theirs[i]),"" if ours[i] == theirs[i] else "   *"))
print("(A place that reads as another is the same memory)")
