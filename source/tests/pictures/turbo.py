#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      turbo.py
#       Purpose :   The speed test with the turbo at 1, 2, 4 and 8 : only the processor should be quicker.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       turbo.py            (after times.py, which makes build/times.rom)
#
import os,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),"build")
NAMES = "nothing,1000 dbra,1000 nop,1000 word reads,1000 word writes,500 words copied,500 longs copied,500 custom reads,200 multiplies,200 divides,500 shift and add,200 calls with movem,100 CIA reads,200 absolute,blit : clear,blit : copy,blit : cookie cut,blit : line of 500,a blit and copying,300 indexed,300 branches".split(",")
def Run(t):
    d = os.path.join(OUT,"turbo{0}".format(t));os.makedirs(d,exist_ok = True)
    subprocess.run([ os.path.join(OUT,"../../../../build/amiga"),"-turbo",str(t),"-rom",os.path.join(OUT,"times.rom"),"-speed","0","-frames","300","-screenshot","t.ppm" ],cwd = d,
                   check = True,capture_output = True,env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"))
    im = Image.open(os.path.join(d,"t.ppm")).convert("RGB").load()
    at = lambda x,y : im[112 + (x >> 1) * 3 + (x & 1) * 2,y * 45 // 16 + 1][0] > 100
    return [ int("".join("1" if at(32 + b * 2 + 1,n * 4 + 1) else "0" for b in range(16)),2) for n in range(21) ]
with ThreadPoolExecutor(4) as pool: r = list(pool.map(Run,(1,2,4,8)))
print("{0:<24}{1:>8}{2:>8}{3:>8}{4:>8}".format("Turbo",1,2,4,8))
for i,n in enumerate(NAMES): print("{0:<24}".format(n) + "".join("{0:>8.2f}".format(r[0][i] / max(1,x[i])) for x in r))
