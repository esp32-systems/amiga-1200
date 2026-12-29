#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Amiga in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import struct,time
from control import *

NAME = "the Amiga"
GREETING = "AMIGACONTROL"
ROMS = "amiga-1200"
HAS = "sound network profile regs type joy mouse"
FRAME_RATE = 3546895 / (227 * 313)   # 49.92 frames a second
REGISTERS = ["D{0}".format(i) for i in range(8)] + ["A{0}".format(i) for i in range(8)] + ["PC","SR"]
REGISTER_ROW = [8,8,2]
FLAGS = ("SR","T-S--III---XNZVC")
ADDRESS_DIGITS = 6
JOYSTICK = { "up":1,"down":2,"left":4,"right":8,"fire":16,"second":32,"yellow":0x80,"green":0x100,"forward":0x200,"back":0x400,"play":0x800 }
PLAYERS = { "1":"1","2":"2" }
DRIVES = { "0":"0","1":"1","2":"2","3":"3" }
TYPING = (9,0)

CHIPS = ["LINE","DMACON","INTENA","INTREQ","BPLCON0","FMODE","DIWSTRT","DIWSTOP","DDFSTRT","DDFSTOP","COP1LC","COP2LC","COPPC"] + ["BPL{0}PT".format(i + 1) for i in range(8)]
CUSTOM = { "dmaconr":0x02,"vposr":0x04,"vhposr":0x06,"joy0dat":0x0A,"joy1dat":0x0C,"adkconr":0x10,"potgor":0x16,"intenar":0x1C,"intreqr":0x1E,
           "dmacon":0x96,"intena":0x9A,"intreq":0x9C,"adkcon":0x9E,"bplcon0":0x100,"bplcon1":0x102,"bplcon2":0x104,"bplcon3":0x106,"bplcon4":0x10C,
           "fmode":0x1FC,"diwstrt":0x8E,"diwstop":0x90,"diwhigh":0x1E4,"ddfstrt":0x92,"ddfstop":0x94,"color00":0x180 }
#
#       The copper's list, as it is in memory. (To where it waits for ever, or a number of lines.)
#
def Copper(link,address,count):
    data = ReadMemory(link,address,count * 4)
    names = { v:k.upper() for k,v in CUSTOM.items() }
    for i in range(count):
        a,b = struct.unpack(">HH",data[i * 4:i * 4 + 4])
        if not a & 1: text = "MOVE #${0:04X},{1}".format(b,names.get(a & 0x1FE,"${0:03X}".format(a & 0x1FE)))
        else: text = "{0} line {1}, across ${2:02X}, mask {3:04X}".format("SKIP" if b & 1 else "WAIT",a >> 8,a & 0xFE,b)
        print("{0:06X} {1:04X} {2:04X}  {3}".format(address + i * 4,a,b,text))
        if a == 0xFFFF and b == 0xFFFE: break

@Command("reset [cold]","reset, or as if it had been switched off",words = (0,1))
def ResetCommand(link,storage,words,args):
    link.Command("RESET","1" if words else "0")

@Command("machine [1200 | 500 | 32]","which it is, 1200, 500 (an A500) or 32 (a CD32), each from its own ROM",words = (0,1))
def MachineCommand(link,storage,words,args):
    if words:
        words[0] = words[0].upper().lstrip("ACD")
        if words[0] not in ("1200","500","32"): raise ControlError("It can be 1200, 500 or 32")
        link.Command("MACHINE","{0:X}".format(int(words[0])));time.sleep(0.5)
    is_ = int(link.Command("MACHINE"),16);print("A CD32" if is_ == 32 else "An A{0}".format(is_))
    if words and str(is_) != words[0]: raise ControlError("The other's ROM isn't in /systems/roms/amiga-1200")

@Command("build [pal | ntsc] [fast megabytes] [chip K] [0 | 1 : the directory drive]","the television, megabytes of fast RAM, K of an A500's chip RAM, and the directory drive, from reset cold",words = (0,4))
def BuildCommand(link,storage,words,args):
    if words: words[0] = "1" if words[0].lower() == "ntsc" else "0"
    ntsc,fast,chip,files = [ int(n,16) for n in link.Command("BUILD",*[ "{0:X}".format(int(w)) for w in words ]).split() ]
    print("{0}, {1}M of fast RAM, {2}K of chip RAM as an A500, and {3} directory drive{4}".format("NTSC" if ntsc else "PAL",fast,chip,"the" if files else "no"," : from reset cold" if words else ""))

@Command("turbo [n]","the CPU's speed, 1 to 8 times",words = (0,1))
def TurboCommand(link,storage,words,args):
    print("The CPU : {0} times".format(int(link.Command("TURBO",*words),16)))

@Command("cd [file]","the CD in a CD32 : a CUE or ISO, or - for none","media",words = (0,1))
def CdCommand(link,storage,words,args):
    print("CD : "+(bytes.fromhex(link.Command("CD",*[ Name(w) for w in words ],timeout = 60)).decode("utf-8") or "none"))

@Command("drive [drive] [file]","the same for the hard drives, 0 and 1 : an HDF. Then reset cold","media",words = (0,2))
def DriveCommand(link,storage,words,args):
    for drive in [ int(words[0]) ] if words else range(2):
        name = link.Command("DRIVE","{0:X}".format(drive),*[ Name(w) for w in words[1:] ],timeout = 60)
        print("Hard drive {0} : {1}".format(drive,bytes.fromhex(name).decode("utf-8") or "none"))

@Command("chips","where the beam is, DMA, interrupts, the display's registers and pointers","memory")
def ChipsCommand(link,storage,words,args):
    for i,(n,v) in enumerate(zip(CHIPS,link.Command("CHIPS").split())): print("{0:8} {1}".format(n,v),end = "\n" if i % 6 == 5 else "   ")
    print()

@Command("dis [address] [count]","disassemble (default : from the PC)","memory",words = (0,2))
def DisCommand(link,storage,words,args):
    address = Number(words[0]) if words else int(link.Command("REGS").split()[16],16)
    for i in range(Number(words[1]) if len(words) > 1 else 20):
        after,text = link.Command("DIS","{0:X}".format(address)).split(" ",1)
        print("{0:06X}  {1}".format(address,text.replace("_"," ")))
        address = int(after,16)

@Command("copper [address] [count]","a copper list (default : the first)","memory",words = (0,2))
def CopperCommand(link,storage,words,args):
    address = Number(words[0]) if words else int(link.Command("CHIPS").split()[10],16)
    Copper(link,address,Number(words[1]) if len(words) > 1 else 0x400)

@Command("io <register> [value]","read a custom register (which can change it), or write it : 3 digits, or its name","memory",words = (1,2))
def IoCommand(link,storage,words,args):
    print(link.Command("IO","{0:X}".format(CUSTOM[words[0].lower()] if words[0].lower() in CUSTOM else Number(words[0])),*[ "{0:X}".format(Number(w)) for w in words[1:] ]))
