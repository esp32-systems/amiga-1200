#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      ntsc.py
#       Purpose :   How long lines and frames are, NTSC and PAL, beside FS-UAE's.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
import os
from concurrent.futures import ThreadPoolExecutor
import pictures as P
NAMES = "VPOSR,last line,5 frames,100 lines,long lines".split(",")
os.makedirs(P.OUT,exist_ok = True)
P.Assemble("ntsc.asm",os.path.join(P.OUT,"ntsc.new"))
data = open(os.path.join(P.OUT,"ntsc.new"),"rb").read().ljust(0x80000,b"\0")

def Read(im,across,down):                                                           # The words, from where the first is $A5C3
    im = im.convert("L");px = im.load();w,h = im.size
    def Word(x,y): return int("".join("1" if x + int(b * across) < w and px[x + int(b * across),y] > 100 else "0" for b in range(16)),2)
    for y in range(0,h // 2):
        for x in range(0,w // 2):
            if px[x,y] > 100 and Word(x,y) == 0xA5C3 and Word(x,y + int(down * 2)) == 0xA5C3 and Word(x,min(h - 1,y + int(down * 3.9))) != 0xA5C4:
                x += int(across / 2)
                while y > 0 and Word(x,y - 1) == 0xA5C3: y -= 1
                return [ Word(x,int(y + (n * 4 + 1.5) * down)) if y + (n * 4 + 1.5) * down < h else 0 for n in range(16) ]
    return [ 0 ] * 16

def Run(what):
    model,ntsc = what
    name = "ntsc-{0}-{1}".format(model,ntsc);rom = os.path.join(P.OUT,name + ".rom")
    if not os.path.exists(rom) or open(rom,"rb").read() != data: open(rom,"wb").write(data)
    isSixty = ntsc or model == "A1200"                                               # (It ends with BEAMCON0 saying NTSC.)
    theirs = Read(P.Theirs(name,rom,model,[ "--ntsc_mode=1" ] if ntsc else []),2,5 / 3 if ntsc else 2)
    ours = Read(P.Ours(name,rom,[ "-machine",model[1:],"-ntsc",str(ntsc) ]),3,3 if isSixty else 45 / 16)
    return ours,theirs

P.SCENES.clear()
runs = [ (m,n) for m in ("A500","A1200") for n in (0,1) ]
with ThreadPoolExecutor(4) as pool: results = list(pool.map(Run,runs))
wrong = 0
for (model,ntsc),(ours,theirs) in zip(runs,results):
    print("{0}, {1:<22}{2:>8}{3:>8}".format(model,"NTSC" if ntsc else "PAL","Ours","FS-UAE"))
    for i in range(15):
        same = abs(ours[i + 1] - theirs[i + 1]) <= (12 if i % 5 in (2,3) else 0);wrong += not same
        value = "{0:04X}" if i % 5 in (0,4) else "{0}"
        print("    {0:<11}{1:<15}{2:>8}{3:>8}{4}".format(NAMES[i % 5],["","BEAMCON0 $20","BEAMCON0 0"][i // 5],value.format(ours[i + 1]),value.format(theirs[i + 1]),"" if same else "   *"))
print("{0} different".format(wrong))
