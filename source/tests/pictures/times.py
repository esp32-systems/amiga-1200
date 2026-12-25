#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      times.py
#       Purpose :   How long things take, beside FS-UAE's A1200 and A500.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
import os,subprocess
from concurrent.futures import ThreadPoolExecutor
import pictures as P
NAMES = "nothing,1000 dbra,1000 nop,1000 word reads,1000 word writes,500 words copied,500 longs copied,500 custom reads,200 multiplies,200 divides,500 shift and add,200 calls with movem,100 CIA reads,200 absolute,blit : clear,blit : copy,blit : cookie cut,blit : line of 500,a blit and copying,300 indexed,300 branches".split(",")
def Read(im,where): return [ int("".join("1" if im[where(32 + b * 2 + 1,n * 4 + 1)][0] > 100 else "0" for b in range(16)),2) for n in range(64) ]
os.makedirs(P.OUT,exist_ok = True)
P.Assemble("times.asm",os.path.join(P.OUT,"times.new"))
P.Assemble("times.asm",os.path.join(P.OUT,"times500.new"),[ "-D","OLD=1" ])
def Run(name):                                                                      # FS-UAE's, and ours
    rom = os.path.join(P.OUT,name + ".rom");isOld = name == "times500"
    data = open(os.path.join(P.OUT,"times500.new" if isOld else "times.new"),"rb").read().ljust(0x80000,b"\0")
    d = bytes(data[:9]) + bytes([ int(name == "cached") ]) + bytes(data[10:])
    if not os.path.exists(rom) or open(rom,"rb").read() != d: open(rom,"wb").write(d)
    return Read(P.Theirs(name,rom,"A500" if isOld else "A1200").load(),lambda x,y : (x + P.SHIFT[0],y * 2 + P.SHIFT[1])),Read(P.Ours(name,rom,[ "-machine","500" ] if isOld else []).load(),lambda x,y : (112 + (x >> 1) * 3 + (x & 1) * 2,y * 45 // 16 + 1))
P.SCENES.clear()
with ThreadPoolExecutor(3) as pool: results = list(pool.map(Run,("times","cached","times500")))
for title,(theirs,ours) in zip(("THE CACHE OFF","THE CACHE ON","AN A500"),results):
    print("{0:<24}{1:^24}{2:^24}{3:^24}".format(title,"No picture","4 low planes","4 high planes"))
    for i,n in enumerate(NAMES):
        print("{0:<24}".format(n) + "".join("{0:>7} {1:>7} {2:>6.2f}  ".format(ours[i + s * 21],theirs[i + s * 21],theirs[i + s * 21] / max(1,ours[i + s * 21])) for s in range(3)))
    print("{0:<24}".format("On average") + "".join("{0:>22.2f}  ".format(2 ** (sum(__import__("math").log2(max(1,theirs[i + s * 21]) / max(1,ours[i + s * 21])) for i in range(1,21) if not NAMES[i].startswith("blit")) / 16)) for s in range(3)) + "\n")
print("(Ours, FS-UAE's, and how much quicker we are)")
