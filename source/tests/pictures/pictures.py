#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      pictures.py
#       Purpose :   Test pictures, made as ROMs, and compared with FS-UAE's.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       python3 pictures.py [-k] [names ...]        -k : keep the pictures even if they are the same
#
#       Each picture is in bands of 16 lines, the last three spare to set up the next, each with its own settings, and random bitmaps. FS-UAE runs without a
#       window, with grab.c to save its picture. It shows 4 super high resolution pixels as 2, so those are only looked at.
#
import os,random,struct,subprocess,sys,concurrent.futures
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.environ.get("OUT",os.path.join(HERE,"build"))
AMIGA = os.path.join(HERE,"../../../build/amiga")
TOP,BANDS = 0x2C,16

class Scene:
    def __init__(self,name):
        self.name = name
        self.random = random.Random(name)
        self.copper = []
        self.data = bytearray()
        self.base = 0x1000 + 0x8000                                             # After the copper list
        self.dma = 0x0380
        self.first = 0x0200
        self.notes = {}
        self.spare = 3                                                          # Lines
    def Move(self,reg,value): self.copper.append((reg,value & 0xFFFF))
    def Wait(self,line,across = 0,mask = 0xFFFE):
        if line > 255 and not getattr(self,"passed",False):
            self.passed = True
            self.copper.append((0xFFDF,0xFFFE))
        self.copper.append((((line & 0xFF) << 8) | across | 1,mask))
    def Put(self,data):                                                         # On 64 bits, as wide fetches need
        while len(self.data) % 8: self.data.append(0)
        at = self.base + len(self.data)
        self.data += data
        return at
    def Bitmap(self,size):
        out = bytearray()                                                       # Runs, and some noise
        while len(out) < size:
            out += self.random.choice([ bytes([self.random.randrange(256)]),bytes([0xFF]),bytes([0]),self.random.randbytes(2),b"\x0F" ])
        return bytes(out[:size])
    def Pointer(self,reg,at): self.Move(reg,at >> 16);self.Move(reg + 2,at)
    def Palette(self,colours = None):
        colours = colours or [ self.random.randrange(1 << 24) for i in range(256) ]
        for bank in range(8):
            for low in (0,1):
                self.Move(0x106,(bank << 13) | (low << 9) | 0x0C00 & 0x1C00)
                for i in range(32):
                    c = colours[bank * 32 + i]
                    n = 0 if low else 4
                    self.Move(0x180 + i * 2,((c >> (16 + n)) & 15) << 8 | ((c >> (8 + n)) & 15) << 4 | (c >> n) & 15)
        self.Move(0x106,0x0C00)
    def Usual(self):
        self.Move(0x08E,0x2C81);self.Move(0x090,0x2CC1);self.Move(0x092,0x0038);self.Move(0x094,0x00D0)
        for r in (0x102,0x108,0x10A): self.Move(r,0)
        self.Move(0x104,0x0024);self.Move(0x10C,0x0011);self.Move(0x1FC,0)
    #
    #       A band : planes with random bitmaps, of so many bytes a line. More registers can be given.
    #
    def Band(self,n,note,planes,con0,width = 40,start = 0x38,stop = 0xD0,fmode = 0,modulo = 0,inside = None,**more):
        line = TOP + n * 16
        self.notes[n] = note
        self.Wait(line - self.spare,0xDD - 0x1D)
        self.Move(0x100,self.first)
        for p in range(planes): self.Pointer(0xE0 + p * 4,self.Put(self.Bitmap((width + modulo) * 16 + 64)))
        self.Move(0x108,more.pop("mod1",modulo));self.Move(0x10A,more.pop("mod2",modulo))
        self.Move(0x092,start);self.Move(0x094,stop);self.Move(0x1FC,fmode)
        for k,v in more.items(): self.Move(int(k[1:],16),v)
        if self.spare == 3: self.Wait(line,0x04)                                # Not while anything is being fetched
        self.Move(0x100,con0 | ((planes & 7) << 12) | (0x10 if planes == 8 else 0))
        if inside: inside(self,line)
        self.Wait(line + 15 - self.spare,0xDD - 0x1D)
        self.Move(0x100,self.first)
    def ROM(self,name):
        words = b"".join(struct.pack(">HH",a,b) for a,b in self.copper) + b"\xFF\xFF\xFF\xFE"
        assert len(words) <= 0x8000,len(words)
        image = words.ljust(0x8000,b"\0") + bytes(self.data)
        while len(image) & 3: image += b"\0"
        rom = open(os.path.join(OUT,"loader.bin"),"rb").read().ljust(0x1000,b"\0")
        rom += struct.pack(">LHH",len(image),self.dma,self.first) + image
        assert len(rom) <= 0x7FFE0,len(rom)
        rom = bytearray(rom.ljust(0x7FFE8,b"\0") + b"\0\0\0\0" + b"\0\x08\0\0" + bytes([0,0x18,0,0x19,0,0x1A,0,0x1B,0,0x1C,0,0x1D,0,0x1E,0,0x1F]))
        rom[0x7FFE8:0x7FFEC] = b"\0\0\0\0"
        s = 0
        for v in struct.unpack(">131072L",rom):
            s += v
            if s > 0xFFFFFFFF: s -= 0xFFFFFFFF
        rom[0x7FFE8:0x7FFEC] = struct.pack(">L",0xFFFFFFFF - s)
        open(name,"wb").write(rom)

# *******************************************************************************************

SCENES = {}
def scene(f): SCENES[f.__name__.lower()] = f;return f
def New(f):
    s = Scene(f)
    s.Palette();s.Usual()
    return s

@scene
def Planes(s):
    for i in range(8): s.Band(i,"low, {0} planes".format(i + 1),i + 1,0x0200,40,c104 = 0x0224 if i == 5 else 0x0024)
    for i in range(4): s.Band(8 + i,"high, {0} planes".format(i + 1),i + 1,0x8200,80,0x3C,0xD4)
    s.Band(12,"high, 8 planes, 32 bit",8,0x8200,80,0x38,0xD0,1)
    s.Band(13,"high, 8 planes, 64 bit",8,0x8200,80,0x38,0xC8,3)                    # (To $D0 it would hide line 255's end from the copper.)
    s.Band(14,"high, 6 planes, page",6,0x8200,80,0x38,0xD0,2)
    s.Band(15,"low, 8 planes, 64 bit",8,0x0200,40,0x38,0xD0,3)

@scene
def Switch(s):                                                                  # Planes on, then off, at each clock of a fetch
    for i in range(16):
        def On(s,line,i = i):
            for y in range(1,12):
                s.Wait(line + y,0x50 + (i & 7) * 2);s.Move(0x100,0x8200 if i & 8 else 0x0200)
                s.Wait(line + y,0x80 + (i & 7) * 2);s.Move(0x100,0xC200 if i & 8 else 0x5200)
        s.Band(i,"off at {0:02X}, on at {1:02X}{2}".format(0x50 + (i & 7) * 2,0x80 + (i & 7) * 2,", high" if i & 8 else ""),4 if i & 8 else 5,0x8200 if i & 8 else 0x0200,80 if i & 8 else 40,0x3C if i & 8 else 0x38,0xD4 if i & 8 else 0xD0,inside = On)

@scene
def Late(s):                                                                    # The planes come on after the fetch should start
    s.spare = 2
    for i in range(8): s.Band(i,"8 planes, FMODE {0}".format(i & 3),8,0x0200,40,fmode = i & 3)
    for i in range(8): s.Band(8 + i,"high, FMODE {0}".format(i & 3),8 if i & 3 else 4,0x8200,80,0x38,0xD0,fmode = i & 3)

@scene
def Scroll(s):
    for i in range(8): s.Band(i,"low, {0:02X}".format(i * 0x21 & 0xFF),5,0x0200,42,0x30,0xD0,c102 = i * 0x21 & 0xFF)
    for i in range(3): s.Band(8 + i,"high, {0:02X}".format(i * 0x25),4,0x8200,84,0x34,0xD4,c102 = i * 0x25)
    s.Band(11,"low 64 bit, scroll 37",8,0x0200,48,0x18,0xD0,3,c102 = 0x0885)
    s.Band(12,"low 32 bit, 21 and 9",6,0x0200,44,0x28,0xD0,1,c102 = 0x0495 & 0xFFFF)
    s.Band(13,"low, quarters of a pixel, 64 bit",4,0x0200,48,0x18,0xD0,3,c102 = 0x2100)
    s.Band(14,"high 64 bit, 30",4,0x8200,96,0x18,0xD0,3,c102 = 0x44EE)
    s.Band(15,"high 32 bit, 5",8,0x8200,88,0x28,0xD0,1,c102 = 0x0055)

@scene
def Fetch(s):
    for i,(a,b,w) in enumerate([ (0x40,0xD0,38),(0x38,0xC8,38),(0x30,0xD8,44),(0x3C,0xD0,40),(0x34,0xD2,42),(0x28,0xD8,46) ]): s.Band(i,"low {0:02X}-{1:02X}".format(a,b),3,0x0200,w,a,b,0,6)
    for i,(a,b,w) in enumerate([ (0x3C,0xCC,76),(0x40,0xD0,76),(0x38,0xD0,80) ]): s.Band(6 + i,"high {0:02X}-{1:02X}".format(a,b),3,0x8200,w,a,b,0,4)
    for i,(a,b,f) in enumerate([ (0x38,0xD0,1),(0x40,0xD0,1),(0x38,0xD0,3),(0x40,0xC8,3),(0x38,0xA0,3) ]): s.Band(9 + i,"low {0:02X}-{1:02X}, FMODE {2}".format(a,b,f),4,0x0200,48,a,b,f)
    s.Band(14,"low, going back",4,0x0200,40,mod1 = -40,mod2 = -20)
    s.Band(15,"high {0:02X}-{1:02X}, FMODE 3".format(0x3C,0xD4),4,0x8200,96,0x3C,0xD4,3)

@scene
def Colours(s):
    s.Band(0,"HAM6",6,0x0A00);s.Band(1,"HAM8",8,0x0A00);s.Band(2,"HAM8 high",8,0x8A00,80,0x38,0xD0,3)
    s.Band(3,"half bright",6,0x0200);s.Band(4,"half bright off",6,0x0200,c104 = 0x0224)
    s.Band(5,"dual, 6 planes",6,0x0600,c106 = 0x0C00);s.Band(6,"dual, 2 in front",6,0x0600,c104 = 0x0064)
    s.Band(7,"dual, 8 planes",8,0x0600,c106 = 0x1000,c104 = 0x0024);s.Band(8,"dual, 3 planes, scrolled",3,0x0600,42,0x30,c102 = 0x0063,c106 = 0x0400)
    s.Band(9,"dual high",4,0x8600,80,0x3C,0xD4,c106 = 0x0C00,c102 = 0x0000);s.Band(10,"BPLAM",5,0x0200,c10C = 0x5511)
    s.Band(11,"BPLAM 8",8,0x0200,c10C = 0xA311);s.Band(12,"HAM8 with BPLAM",8,0x0A00,c10C = 0x3C11);s.Band(13,"HAM6 high",6,0x8A00,80,0x38,0xD0,1,c10C = 0x0011)
    s.Band(14,"HAM, 5 planes",5,0x0A00);s.Band(15,"half bright, high",6,0x8200,80,0x38,0xD0,1)

@scene
def Windows(s):
    for i,(a,b) in enumerate([ (0x81,0xC1),(0x91,0xB1),(0x71,0xD1),(0x84,0xBE),(0xA0,0x00) ]): s.Band(i,"across {0:02X}-{1:02X}".format(a,b),4,0x0200,c08E = 0x2C00 | a,c090 = 0x2C00 | b)
    s.Band(5,"border blank",4,0x0201,c08E = 0x2CA1,c090 = 0x2CA1,c106 = 0x0C20)
    s.Band(6,"DIWHIGH",4,0x0200,c106 = 0x0C00,c08E = 0x2C10,c090 = 0x2C80,c1E4 = 0x2120)
    def Colours(s,line):
        for y in range(1,12,2):
            s.Wait(line + y,0x40)
            for i in range(18): s.Move(0x180 + (i % 8) * 2,s.random.randrange(0x1000))
    s.Band(7,"colours in the line",3,0x0200,c08E = 0x2C81,c090 = 0x2CC1,inside = Colours)
    s.Palette()
    def Scrolls(s,line):
        for y in range(1,12):
            s.Wait(line + y,0x50 + y * 8);s.Move(0x102,y * 0x11)
    s.Band(9,"scroll in the line",3,0x0200,42,0x30,inside = Scrolls)
    def Modes(s,line):
        for y in range(1,12):
            s.Wait(line + y,0x40 + y * 8);s.Move(0x100,0x5200);s.Wait(line + y,0x60 + y * 8);s.Move(0x100,0x1200);s.Wait(line + y,0xDF);s.Move(0x100,0x4200)
    s.Band(10,"planes in the line",5,0x0200,c102 = 0,inside = Modes)
    def Off(s,line):
        for y in range(1,12):
            s.Wait(line + y,0x40 + y * 4);s.Move(0x104,0x0224);s.Move(0x10C,y << 8);s.Wait(line + y,0xDF);s.Move(0x10C,0x0011)
    s.Band(11,"BPLCON4 in the line",4,0x0200,inside = Off)
    s.Band(12,"window shut",4,0x0200,c10C = 0x0011,c08E = 0xFF81,c090 = 0x2CC1);s.Move(0x08E,0x2C81)
    def Copy(s,line):
        for y in range(1,12): s.Wait(line + y,0x38 + y * 8);s.Move(0x180,0xF00);s.Move(0x180,0x0F0);s.Move(0x180,0x00F)
    s.Band(13,"background in the line",0,0x0200,inside = Copy)
    s.Band(14,"with 6 planes",6,0x0200,c104 = 0x0224,inside = Copy)
    s.Band(15,"with 4 high",4,0x8200,80,0x3C,0xD4,inside = Copy)

@scene
def Open(s):                                                                    # Windows whose right comes before their left : never shut
    for i,(a,b,h) in enumerate([ (0x81,0x0A,0x0100),(0x81,0x80,0x0100),(0x81,0x81,0x0100),(0xC1,0x91,0x0100),(0x20,0x10,0x2120),(0x81,0x82,0x0100),(0x81,0xE0,0x2100) ]):
        s.Band(i * 2,"{0:02X}-{1:02X}, DIWHIGH {2:04X}".format(a,b,h),4,0x0200,c08E = 0x2C00 | a,c090 = 0x2C00 | b,c1E4 = h)

@scene
def Stays(s):                                                                   # Rights near or past the end of a line : open in the next
    for i,(a,b) in enumerate([ (0xB1,0xC0),(0xB1,0xC4),(0xB1,0xC5),(0xB1,0xC6),(0xB1,0xC7),(0xB1,0xC8),(0xB1,0xC9),(0xB1,0xCC),(0xB1,0xD0),(0xB1,0xD8),(0xB1,0xE0),(0xB1,0xF0),(0xFF,0xFF),(0xFF,0xC1),(0x20,0xC1),(0x05,0xC1) ]):
        s.Band(i,"{0:02X}-{1:02X}".format(a,b),4,0x0201,c08E = 0x2C00 | a,c090 = 0x2C00 | b,c106 = 0x0C20)

def Sprite(s,x,uses,words,attached = 0):                                        # uses : (top, height) down the screen
    data = b""
    for top,height in uses:
        a = ((top & 0xFF) << 8) | (x >> 1) & 0xFF
        b = (((top + height) & 0xFF) << 8) | attached | (top >> 8) << 2 | ((top + height) >> 8) << 1 | (x & 1)
        data += struct.pack(">H",a) + b"\0\0" * (words - 1) + struct.pack(">H",b) + b"\0\0" * (words - 1)
        data += b"".join(s.random.randbytes(words * 4) for i in range(height))
    return s.Put(data + b"\0" * (words * 4))

def Sprites(s,mode,bank,planes,con3 = 0x0C00,con0 = 0x0200,stop = 0xD0):
    s.dma = 0x03A0
    words = { 0:1,1:2,2:2,3:4 }[mode]
    s.Move(0x1FC,(mode << 2) | (3 if planes == 8 else 0));s.Move(0x106,con3);s.Move(0x10C,bank)
    uses = [ (TOP + 2 + i * 32,18 + i) for i in range(8) ]
    for n in range(8): s.Pointer(0x120 + n * 4,Sprite(s,[ 0x7C,0x90,0xB3,0xC1,0x102,0x106,0x150,0x157 ][n] + (0 if n & 1 else 3),uses,words))
    for i,con2 in enumerate((0x00,0x09,0x12,0x1B,0x24,0x01,0x20,0x24)):
        s.Band(i * 2,"BPLCON2 {0:02X}".format(con2),planes,con0,stop = stop,c104 = con2 | 0x200,fmode = (mode << 2) | (3 if planes == 8 else 0))
        s.Band(i * 2 + 1,"BPLCON2 {0:02X}, dual".format(con2),planes,con0 | 0x400,stop = stop,c104 = con2 | 0x200 | (0x40 if i & 1 else 0),fmode = (mode << 2) | (3 if planes == 8 else 0))

@scene
def Sprites16(s): Sprites(s,0,0x0011,3)
@scene
def Sprites32(s): Sprites(s,1,0x00A7,5)
@scene
def Sprites64(s): Sprites(s,3,0x0032,8,stop = 0xC0)                                   # (Not C8 : see _FetchSome(), FS-UAE is different)
@scene
def SpritesHigh(s): Sprites(s,3,0x0045,4,0x0C80)
@scene
def SpritesBorder(s):
    s.Move(0x08E,0x2C99);s.Move(0x090,0x2CA1)
    Sprites(s,1,0x0011,2,0x0C02,0x0201)

@scene
def Attached(s):
    s.dma = 0x03A0
    s.Move(0x1FC,0);s.Move(0x10C,0x0034)
    for n in range(8):
        x = 0x90 + (n >> 1) * 40 + (5 if n == 5 else 0)
        s.Pointer(0x120 + n * 4,Sprite(s,x,[ (TOP + 3 + i * 40,21) for i in range(6) ],1,0x80 if n & 1 else 0))
    for i in range(16): s.Band(i,"attached, BPLCON2 {0:02X}".format([0x24,0,0x09,0x12][i & 3]),4,0x0200,c104 = [0x24,0,0x09,0x12][i & 3])

@scene
def Reused(s):                                                                  # The copper moves sprites along the line
    s.dma = 0x0380
    for n in range(8): s.Pointer(0x120 + n * 4,s.Put(b"\0" * 16))
    def Again(s,line):
        for y in range(2,12):
            s.Wait(line + y,0x30)
            s.Move(0x142,0);s.Move(0x146,0xF00F);s.Move(0x144,0xAAFF)
            for k in range(5): s.Move(0x140,0x48 + k * 16 + y);s.Wait(line + y,0x40 + k * 16 + 8)
            s.Move(0x142,0)
    for i in range(16): s.Band(i,"a sprite again and again",i % 5,0x0200,inside = Again)

@scene
def Interlace(s):
    s.first = 0x0204
    s.laced = True
    for i in range(16): s.Band(i,"high, laced",4 if i & 1 else 2,0x8204,80,0x3C,0xD4)

# *******************************************************************************************

def Ours(name,rom,options = []):
    out = os.path.join(OUT,name + "-ours.ppm")
    subprocess.run([ AMIGA,"-rom",rom,"-speed","0","-frames","200" if name not in SCENES else "60","-screenshot",out ] + options,cwd = OUT,timeout = 50,capture_output = True,check = True,
                   env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"))
    return Image.open(out).convert("RGB")

def Theirs(name,rom,model = "A1200",options = []):
    out = os.path.join(OUT,name + "-uae.ppm")
    if os.path.exists(out) and os.path.getmtime(out) > os.path.getmtime(rom): return Image.open(out).convert("RGB")
    env = dict(os.environ,SDL_VIDEODRIVER = "offscreen",SDL_AUDIODRIVER = "dummy",ALSOFT_DRIVERS = "null",LD_PRELOAD = os.path.join(OUT,"grab.so"),GRAB_SECONDS = "6",GRAB_FILE = out)
    subprocess.run([ "fs-uae","--base_dir=" + os.path.join(OUT,"uae"),"--amiga_model=" + model,"--kickstart_file=" + rom,"--fullscreen=0","--window_width=752",
                     "--window_height=572","--zoom=full","--keep_aspect=0","--video_sync=0","--texture_filter=nearest","--uae_collision_level=full" ] + options,env = env,cwd = OUT,timeout = 50,capture_output = True)
    return Image.open(out).convert("RGB")

SHIFT = (42,36)                                                                   # Where our first pixel is in FS-UAE's picture

#
#       Blits, or lines, for blits.asm : registers in the order it wants them.
#
def Blits(name,count):
    r = random.Random(name);out = struct.pack(">H",count)
    usual = [ 0x09F0,0x0FCA,0x0FE2,0x07CA,0x0BCA,0x0B0A,0x0BFA,0x0DFC,0x0100,0x01F0,0x0D3C ]
    at = lambda : 0x10000 + r.randrange(80 * 150) * 2 + 80 * 25
    for i in range(count):
        if name == "lines":
            dx,dy = r.randrange(1,200),r.randrange(1,100)
            if r.random() < 0.5: dx = r.randrange(0,30)
            big,small = max(dx,dy),min(dx,dy)
            octant = r.randrange(8)
            error = 4 * small - 2 * big
            sign = 0x40 if error < 0 else 0
            place = 0x10000 + r.randrange(100,150) * 80 + r.randrange(15,25) * 2
            con0 = r.randrange(16) << 12 | 0x0B00 | r.choice([ 0xCA,0x4A,0x5A,0xFA,0xEA ])
            con1 = r.choice([ 0,0,r.randrange(16) ]) << 12 | sign | octant << 2 | r.choice([ 0,0,2 ]) | 1
            out += struct.pack(">7H4L4hH",con0,con1,0xFFFF,0xFFFF,0x8000,r.choice([ 0xFFFF,r.randrange(65536) ]),0,error & 0xFFFF,0,place,place,4 * (small - big),4 * small,80,80,((big + 1) << 6) | 2)
        else:
            con0 = r.choice(usual) | r.choice([ 0,r.randrange(16) << 12 ]) if r.random() < 0.7 else r.randrange(65536)
            con1 = r.choice([ 0,r.randrange(16) << 12 | r.choice([ 0,2 ]),r.choice([ 0x0A,0x12,0x0E,0x16,0x08,0x10 ]) ])
            if not con0 & 0x0E00: con1 &= ~0x18                                 # (Filling from nothing is different, and no use.)
            w = r.randrange(1,20);m = [ 80 - w * 2 if r.random() < 0.6 else r.randrange(-10,30) * 2 for k in range(4) ]
            p = [ at() for k in range(4) ]
            if r.random() < 0.3: p[3] = p[r.randrange(3)] + r.randrange(-3,4) * 2
            out += struct.pack(">7H4L4hH",con0,con1,r.choice([ 0xFFFF,r.randrange(65536) ]),r.choice([ 0xFFFF,r.randrange(65536) ]),r.randrange(65536),r.randrange(65536),r.randrange(65536),*p,*m,r.randrange(1,12) << 6 | w)
    return out

def Assemble(source,out,options = []):
    asl = os.environ.get("ASL","/aux/builds/asl-releases/asl")
    subprocess.run([ asl,"-q" ] + options + [ "-o",out + ".p",os.path.join(HERE,source) ],check = True)
    subprocess.run([ os.path.join(os.path.dirname(asl),"p2bin"),"-q",out + ".p",out ],check = True,capture_output = True)

def Compare(name):
    rom = os.path.join(OUT,name + ".rom")
    if name in ("areas","lines"):
        s = Scene(name)
        Assemble("blits.asm",rom + ".new")
        data = open(rom + ".new","rb").read().ljust(0x1000,b"\0") + Blits(name,400);open(rom + ".new","wb").write(data.ljust(0x80000,b"\0"))
    elif name == "collide":                                                     # A program, which shows what it read
        s = Scene(name)
        Assemble("collide.asm",rom + ".new")
        data = open(rom + ".new","rb").read();open(rom + ".new","wb").write(data.ljust(0x80000,b"\0"))
    else:
        s = New(name);SCENES[name](s)
        s.ROM(rom + ".new")
    if not os.path.exists(rom) or open(rom,"rb").read() != open(rom + ".new","rb").read(): os.replace(rom + ".new",rom)
    else: os.remove(rom + ".new")
    theirs,ours = Theirs(name,rom).load(),Ours(name,rom).load()
    a,b,c = Image.new("RGB",(704,256)),Image.new("RGB",(704,256)),Image.new("RGB",(704,256))
    wrong = [0] * 16
    where = {}
    for y in range(256):
        row = y * 45 // 16
        for x in range(704):
            p = ours[112 + (x >> 1) * 3 + (x & 1) * 2,row]
            q = theirs[x + SHIFT[0],y * 2 + SHIFT[1]] if 0 <= x + SHIFT[0] < 752 and y * 2 + SHIFT[1] < 572 else (0,0,0)
            a.putpixel((x,y),p);b.putpixel((x,y),q)
            if p != q:
                wrong[y >> 4] += 1;where.setdefault(y >> 4,[]).append((x,y & 15));c.putpixel((x,y),(255,255,255))
    both = Image.new("RGB",(704,768));both.paste(a,(0,0));both.paste(b,(0,256));both.paste(c,(0,512))
    both.save(os.path.join(OUT,name + ".png"))
    lines = [ "{0:<14} {1}".format(name,"the same" if sum(wrong) == 0 else "{0} pixels different".format(sum(wrong))) ]
    for i in range(16):
        if wrong[i]:
            xs = [ x for x,y in where[i] ];ys = sorted(set(y for x,y in where[i]))
            lines.append("    {0:2} {1:<32} {2:5}  across {3}-{4}, lines {5}".format(i,s.notes.get(i,""),wrong[i],min(xs),max(xs)," ".join(map(str,ys))))
    return sum(wrong),"\n".join(lines)

if __name__ == "__main__":
    os.makedirs(OUT,exist_ok = True)
    Assemble("loader.asm",os.path.join(OUT,"loader.bin"))
    flags = subprocess.run([ "sdl2-config","--cflags" ],capture_output = True,text = True).stdout.split()
    subprocess.run([ "gcc","-shared","-fPIC","-O2","-o",os.path.join(OUT,"grab.so"),os.path.join(HERE,"grab.c"),"-ldl" ] + flags,check = True)
    names = sys.argv[1:] or list(SCENES) + [ "collide","areas","lines" ]
    with concurrent.futures.ThreadPoolExecutor(6) as pool: results = list(pool.map(Compare,names))
    for bad,text in results: print(text)
    print("{0} of {1} pictures the same".format(sum(1 for bad,t in results if bad == 0),len(results)))
    sys.exit(any(bad for bad,t in results))
