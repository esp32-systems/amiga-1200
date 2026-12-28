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
#       turbo.py [-b]       (after times.py, which makes build/times.rom) -b : on the board as well, which should be the same
#
import os,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
ROM = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../../build/roms/amiga-1200/amiga-os-310-a1200.rom")
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)),"build")
NAMES = "nothing,1000 dbra,1000 nop,1000 word reads,1000 word writes,500 words copied,500 longs copied,500 custom reads,200 multiplies,200 divides,500 shift and add,200 calls with movem,100 CIA reads,200 absolute,blit : clear,blit : copy,blit : cookie cut,blit : line of 500,a blit and copying,300 indexed,300 branches".split(",")
def Run(t):
    d = os.path.join(OUT,"turbo{0}".format(t));os.makedirs(d,exist_ok = True)
    subprocess.run([ os.path.join(OUT,"../../../../build/amiga"),"-turbo",str(t),"-rom",os.path.join(OUT,"times.rom"),"-speed","0","-frames","300","-screenshot","t.ppm" ],cwd = d,
                   check = True,capture_output = True,env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"))
    im = Image.open(os.path.join(d,"t.ppm")).convert("RGB").load()
    at = lambda x,y : im[112 + (x >> 1) * 3 + (x & 1) * 2,y * 45 // 16 + 1][0] > 100
    return [ int("".join("1" if at(32 + b * 2 + 1,n * 4 + 1) else "0" for b in range(16)),2) for n in range(21) ]
def Board(link,t):                                                                  # The program put in chip RAM, and started
    rom = open(os.path.join(OUT,"times.rom"),"rb").read()
    at = rom.index(bytes.fromhex("51C8FFFC4E")) + 4
    code = rom[at + (4 if rom[at + 1] == 0xF8 else 6):][:0x2000]
    link.Command("TURBO","1");link.Command("RESET","1")
    for i in range(50):                                                             # The ROM is at 0 till Kickstart moves it
        link.Command("RUN","4");control.WaitFrames(link,20)
        if i > 1 and control.ReadMemory(link,0x400,8) != open(ROM,"rb").read()[0x400:0x408]: break
    link.Command("PAUSE")
    for reg in ("9A","96","9C"): link.Command("IO",reg,"7FFF")
    control.WriteMemory(link,0xF00,bytes.fromhex("70084E7B00024BF900DFF0004FF90001FF0013FC000300BFE20113FC000200BFE0014EF900002000"))
    control.WriteMemory(link,0x2000,code);control.WriteMemory(link,0x400,bytes(128))
    link.Command("SETREG","SR","2700");link.Command("SETREG","PC","F00")
    link.Command("TURBO",str(t));link.Command("RUN","12C");control.WaitFrames(link,60)
    data = control.ReadMemory(link,0x400,42)
    return [ data[i] * 256 + data[i + 1] for i in range(0,42,2) ]
with ThreadPoolExecutor(4) as pool: r = list(pool.map(Run,(1,2,4,8)))
print("{0:<24}{1:>8}{2:>8}{3:>8}{4:>8}".format("Turbo",1,2,4,8))
for i,n in enumerate(NAMES): print("{0:<24}".format(n) + "".join("{0:>8.2f}".format(r[0][i] / max(1,x[i])) for x in r))
if "-b" in sys.argv:
    sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
    import control
    link = control.Link(control.DEFAULT_PORT)
    try:
        for t,pc in zip((1,2,4,8),r):
            board = Board(link,t)
            print("Turbo {0} on the board : {1}".format(t,"the same" if board == pc else "the same, within one clock" if max(abs(a - b) for a,b in zip(pc,board)) < 2 else "different\n  {0}\n  {1}".format(pc,board)))
    finally:
        link.Command("TURBO","1");link.Command("RESET","1");link.Command("RESUME");link.Close()
