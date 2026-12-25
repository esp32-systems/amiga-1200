#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      times.py
#       Purpose :   How long things take, beside FS-UAE's A1200.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
import os
import pictures as P
NAMES = "nothing,1000 dbra,1000 nop,1000 word reads,1000 word writes,500 words copied,500 longs copied,500 custom reads,200 multiplies,200 divides,500 shift and add,200 calls with movem,100 CIA reads,200 absolute,blit : clear,blit : copy,blit : cookie cut,blit : line of 500,a blit and copying,300 indexed,300 branches".split(",")
rom = os.path.join(P.OUT,"times.rom")
os.makedirs(P.OUT,exist_ok = True)
P.Assemble("times.asm",rom + ".new")
data = open(rom + ".new","rb").read().ljust(0x80000,b"\0")
os.remove(rom + ".new")
if not os.path.exists(rom) or open(rom,"rb").read() != data: open(rom,"wb").write(data)
def Read(im,where): return [ int("".join("1" if im[where(32 + b * 2 + 1,n * 4 + 1)][0] > 100 else "0" for b in range(16)),2) for n in range(64) ]
P.SCENES.clear()
theirs = Read(P.Theirs("times",rom).load(),lambda x,y : (x + P.SHIFT[0],y * 2 + P.SHIFT[1]))
ours = Read(P.Ours("times",rom).load(),lambda x,y : (112 + (x >> 1) * 3 + (x & 1) * 2,y * 45 // 16 + 1))
print("{0:<24}{1:^24}{2:^24}{3:^24}".format("","No picture","4 low planes","4 high planes"))
for i,n in enumerate(NAMES):
    print("{0:<24}".format(n) + "".join("{0:>7} {1:>7} {2:>6.2f}  ".format(ours[i + s * 21],theirs[i + s * 21],theirs[i + s * 21] / max(1,ours[i + s * 21])) for s in range(3)))
print("(Ours, FS-UAE's, and how much quicker we are)")
