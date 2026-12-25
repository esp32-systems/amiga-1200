#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      cd32.py
#       Purpose :   The CD32 : Akiko, the CD, its music, the pad and the memory that is kept.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#   cd32.asm uses each by the ROM's own libraries, from a disk. The CD is made here, one track of data and two that are tones.
#   It is started twice, as the second time has to find what the first kept, and once more with the CD as an ISO.
#   It needs only the CD32's ROM, in build/roms.
#
import math,os,shutil,struct,subprocess,sys,wave
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../pictures"))
import makecd,pictures as P
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__),"../../.."))
OUT = os.path.join(ROOT,"build/scratch/cd32")
BUTTONS = [ ("fire",1 << 22),("second",1 << 23),("yellow",1 << 21),("green",1 << 20),("forward",1 << 19),("back",1 << 18),("play",1 << 17),("up",8),("down",4),("left",2),("right",1) ]
failed = 0

def Check(name,ok,said = ""):
    global failed
    failed += not ok
    print("  {0:<46}{1}{2}".format(name,"right" if ok else "WRONG","" if ok else "  "+str(said)))

def Disk(name):
    P.Assemble(os.path.join(os.path.dirname(os.path.abspath(__file__)),"cd32.asm"),name)
    d = bytearray(open(name,"rb").read().ljust(901120,b"\0"))
    s = sum(struct.unpack(">256L",d[:1024]))
    while s >> 32: s = (s & 0xFFFFFFFF)+(s >> 32)
    d[4:8] = struct.pack(">L",~s & 0xFFFFFFFF)
    open(name,"wb").write(d)

def Tone(name,left,right,seconds):
    with wave.open(name,"wb") as w:
        w.setnchannels(2);w.setsampwidth(2);w.setframerate(44100)
        w.writeframes(b"".join(struct.pack("<hh",int(12000*math.sin(2*math.pi*left*i/44100)),int(12000*math.sin(2*math.pi*right*i/44100))) for i in range(int(44100*seconds))))

def Planes(first):
    p = [ (first+i*37) & 255 for i in range(32) ]
    return [ sum(((v >> n) & 1) << (31-i) for i,v in enumerate(p)) for n in range(8) ]

def Run(cd,name,frames = 1800,more = ""):
    do = ",".join("{0}:{1}".format(950+i*40,b) for i,(b,_) in enumerate(BUTTONS))
    env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
    subprocess.run([ os.path.join(ROOT,"build/amiga"),"-storage",OUT,"-machine","32","-cd",cd,"-adf0","cd32.adf","-headless","-speed","0","-frames",str(frames),"-do",do+more,
                     "-dump",name+".dump","-wav",name+".wav","-screenshot",name+".ppm" ],cwd = OUT,env = env,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL,timeout = 100)
    return open(os.path.join(OUT,name+".dump"),"rb").read()[0x60000:0x60000+2352]

def Frequency(name,side):                                                           # Of the loudest second
    with wave.open(os.path.join(OUT,name)) as w: rate,data = w.getframerate(),w.readframes(w.getnframes())
    s = [ v for v, in struct.iter_unpack("<h",data) ][side::2]
    at = max(range(0,len(s)-rate,rate//4),key = lambda i: sum(abs(v) for v in s[i:i+rate:7]))
    s = s[at:at+rate]
    return sum(a < 0 <= b for a,b in zip(s,s[1:])),max(s)

def Main():
    shutil.rmtree(OUT,ignore_errors = True);os.makedirs(os.path.join(OUT,"files/S"))
    os.symlink(os.path.join(ROOT,"build/roms"),os.path.join(OUT,"roms"))
    with open(os.path.join(OUT,"files/S/Some-File"),"w") as f: f.write("Some data\n"*500)
    Disk(os.path.join(OUT,"cd32.adf"))
    Tone(os.path.join(OUT,"a.wav"),1000,1500,5);Tone(os.path.join(OUT,"b.wav"),400,400,3)
    for n in "test.cue","test.iso": makecd.main(os.path.join(OUT,n),"TEST",os.path.join(OUT,"files"),"",*[ os.path.join(OUT,n) for n in ("a.wav","b.wav") ])
    volume = open(os.path.join(OUT,"test.iso"),"rb").read()
    with open(os.path.join(OUT,"files.cue"),"w") as f:                                # The same CD, as a file for each track
        f.write('FILE "test.iso" BINARY\n TRACK 01 MODE1/2048\n  INDEX 01 00:00:00\nFILE "a.wav" WAVE\n TRACK 02 AUDIO\n  PREGAP 00:02:00\n  INDEX 01 00:00:00\n'
                'FILE "b.wav" WAVE\n TRACK 03 AUDIO\n  INDEX 01 00:00:00\n')
    first,second,iso,files = [ Run(*a) for a in (("/test.cue","first"),("/test.cue","second"),("/test.iso","iso"),("/files.cue","files")) ]
    r = first
    Check("It reached its end",r[:4] == b"DONE" and second[:4] == b"DONE",r[:4])
    Check("Akiko's identity",r[4:8] == b"\xC0\xCA\xCA\xFE",r[4:8].hex())
    Check("Pixels to planes",[ *struct.unpack(">16L",r[8:72]) ] == Planes(11)+Planes(11+32*37),r[8:72].hex())
    Check("The kept memory : nothing at first",r[72:88] == bytes(16),r[72:88])
    Check("then it is stored, and there",r[88:92] == bytes(4) and r[92:108] == b"What a game kept",r[88:108])
    Check("and there the next time it is on",second[72:88] == b"What a game kept",second[72:88])
    Check("The CD's commands give no errors",r[240:244] == bytes(4),r[240:244].hex())
    data = len(volume)//2048
    entries = [ (r[i],r[i+1],struct.unpack(">L",r[i+2:i+6])[0]) for i in range(244,268,6) ]
    total = data+150+5*75+3*75
    Check("Its contents",[ (e[0] & 0xF0,e[1],e[2]) for e in entries[1:] ] == [ (0x40,1,0),(0,2,data+150),(0,3,data+150+375) ] and entries[0][1:] == (3,total),entries)
    Check("Data",r[304:2352] == volume[16*2048:17*2048],r[304:320].hex())
    Check("Where it is, playing",r[294] == 2 or r[293] == 2,r[292:304].hex())
    l,right = Frequency("first.wav",0),Frequency("first.wav",1)
    Check("The music's left and right",abs(l[0]-1000) < 3 and abs(right[0]-1500) < 3 and l[1] > 6000,(l,right))
    said = struct.unpack(">32L",r[112:240])[:struct.unpack(">H",r[110:112])[0]]
    # (The first time the ROM looks, it only sees that something is there)
    Check("It is a CD32's pad",len(said) > 1 and all(s >> 28 == 1 for s in said[1:]),[ hex(s) for s in said ])
    pressed = [ s & 0x0FFFFFFF for s in said if s & 0x0FFFFFFF ]
    Check("Its buttons, and directions",pressed == [ b for _,b in BUTTONS ],[ hex(s) for s in said ])
    Check("An ISO's data",iso[304:2352] == volume[16*2048:17*2048],iso[304:320].hex())
    Check("A file for each track : contents and data",files[244:268] == r[244:268] and files[304:2352] == r[304:2352],files[244:268].hex())
    l,right = Frequency("files.wav",0),Frequency("files.wav",1)
    Check("and its music",abs(l[0]-1000) < 3 and abs(right[0]-1500) < 3 and l[1] > 6000,(l,right))
    changed = Run("/test.iso","changed",4000,",1900:cd=/test.cue,1902:reset")                # (Its interrupt is waiting at the reset. The second has more tracks)
    Check("It starts after a change of CD, and a reset",changed[:4] == b"DONE" and changed[244:268] == r[244:268],changed[244:268].hex())
    print("{0} failed".format(failed))
    return failed != 0

if __name__ == "__main__": sys.exit(Main())
