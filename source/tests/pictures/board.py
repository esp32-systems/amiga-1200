#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      board.py
#       Purpose :   The test pictures on the board, compared with the PC's.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       python3 board.py [names ...]        Run pictures.py first, as its pictures are used.
#
import os,struct,sys,time
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
import control
from PIL import Image
import pictures

def Show(link,name):
    rom = open(os.path.join(pictures.OUT,name + ".rom"),"rb").read()
    size,dma,first = struct.unpack(">LHH",rom[0x1000:0x1008])
    link.Command("RESET","1");link.Command("RUN","2");time.sleep(0.2)            # Nothing left from the one before
    link.Command("PAUSE")
    def Register(reg,value): link.Command("IO","{0:X}".format(reg),"{0:X}".format(value))
    for reg in (0x9A,0x96,0x9C): Register(reg,0x7FFF)
    control.WriteMemory(link,0xF00,b"\x60\xFE")                                 # The CPU goes round and round
    link.Command("SETREG","SR","2700");link.Command("SETREG","PC","F00")
    control.WriteMemory(link,0x1000,rom[0x1008:0x1008 + size])
    for i in range(8): Register(0x142 + i * 8,0)
    Register(0x100,first);Register(0x80,0);Register(0x82,0x1000);Register(0x84,0);Register(0x86,0x1000)
    Register(0x96,0x8000 | dma)
    link.Command("RUN","6")
    time.sleep(0.4)
    rows = control.Rows(link)
    return rows

if __name__ == "__main__":
    link = control.Link(control.DEFAULT_PORT)
    bad = 0
    keep = "-k" in sys.argv
    if keep: sys.argv.remove("-k")
    try:
        for name in sys.argv[1:] or list(pictures.SCENES):
            rows = Show(link,name)
            pc = Image.open(os.path.join(pictures.OUT,name + "-ours.ppm")).convert("RGB")
            wrong = [ y for y in range(720) if bytes(rows[y]) != pc.crop((0,y,1280,y + 1)).tobytes() ]
            bad += len(wrong) != 0
            if wrong and keep: control.SavePNG(os.path.join(pictures.OUT,name + "-board.png"),rows)
            print("{0:<14} {1}".format(name,"the same" if not wrong else "{0} rows different, {1}-{2}".format(len(wrong),wrong[0],wrong[-1])),flush = True)
    finally:
        link.Command("RESET","1");link.Command("RESUME");link.Close()
    sys.exit(bad != 0)
