#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      notes.py
#       Purpose :   Paula's notes : their frequencies and levels, against what they should be, and FS-UAE's.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
import math,os,struct,subprocess,sys,wave
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,os.path.join(HERE,"../pictures"))
import pictures as P
OUT = os.path.join(HERE,"build");os.makedirs(OUT,exist_ok = True)
CLOCK = 3546895

def Sine(n,top = 127): return bytes(int(round(top * math.sin(2 * math.pi * i / n))) & 255 for i in range(n))
WAVES = { 32:0,16:0x100,64:0x200,8:0x300,"noise":0x400,"volumes":0x1000 }
memory = bytearray(0x2000)
for n in (32,16,64,8): memory[WAVES[n]:WAVES[n] + n] = Sine(n)
memory[0x400:0xC00] = np.random.default_rng(1).integers(-100,100,2048).astype(np.int8).tobytes()

#        name                  channel period volume words wave  ADKCON odd   the frequency, how loud and which side, that it should be
NOTES = [ ("channel 0",0,428,64,16,32,0,0),("channel 1",1,428,64,16,32,0,0),("channel 2",2,428,64,16,32,0,0),("channel 3",3,428,64,16,32,0,0),
          ("period 214",0,214,64,16,32,0,0),("period 856",0,856,64,16,32,0,0),("period 124",0,124,64,32,64,0,0),("period 135, 8 long",1,135,64,4,8,0,0),
          ("period 5000",2,5000,64,4,8,0,0),("period 60, too quick",0,60,64,32,64,0,0),("volume 32",0,428,32,16,32,0,0),("volume 1",3,428,1,16,32,0,0),
          ("volume 127, as 64",0,428,127,16,32,0,0),("the CPU's",0,428,64,16,32,0,2),("the CPU's, 3",3,856,64,16,32,0,2),
          ("filter, 1036Hz",0,428,64,4,8,0,1),("filter, 3284Hz",0,135,64,4,8,0,1),("filter, 6930Hz",0,64 * 2,64,2,"half",0,1),
          ("0 changes 1's volume",1,428,64,16,32,0x8001,4),("1 changes 2's period",2,428,64,16,32,0x8020,4) ]
WAVES["half"] = 0xD00;memory[0xD00:0xD04] = Sine(4)
memory[0x1000:0x1004] = struct.pack(">2H",64,32)

def Expected(n):
    name,ch,period,volume,words,wave_,adk,odd = n
    clocks = max(period,113) if odd & 2 == 0 else period
    return CLOCK / (clocks * (words * 2)),min(volume,64) / 64 if volume < 65 else 1.0,0 if ch in (0,3) else 1

def Measure(data,rate):                                                             # The strongest frequency, to 0.01%, and its level
    n = len(data);w = np.hanning(n);f = np.abs(np.fft.rfft(data * w,n * 8));k = int(np.argmax(f[8 * 8:])) + 64
    a,b,c = np.log(f[k - 1:k + 2] + 1e-9);k += 0.5 * (a - c) / (a - 2 * b + c)
    return k * rate / (n * 8),f[int(round(k))] / w.sum() * 2

def Load(name):
    with wave.open(name) as w:
        rate,ch,width = w.getframerate(),w.getnchannels(),w.getsampwidth();d = w.readframes(w.getnframes())
    a = np.frombuffer(d[:len(d) // 4 * 4],dtype = "<i2" if width == 2 else "<f4").astype(float).reshape(-1,ch)
    return rate,a[:,:2]

def Segments(rate,a):                                                               # Where each note is : after the silences between
    block = rate // 100                                                             # (How much it moves : a level can be left behind)
    level = np.array([ np.ptp(a[i:i + block],axis = 0).max() for i in range(0,len(a) - block,block) ]);on = level > max(level) * 0.004
    out,start = [],None
    for i,o in enumerate(on):
        if o and start is None: start = i
        if start is not None and not o and not on[i:i + 20].any(): out.append((start * block,i * block));start = None
    return [ s for s in out if s[1] - s[0] > rate * 0.3 ]

if __name__ == "__main__":
    rom = os.path.join(OUT,"notes.rom")
    subprocess.run([ "true" ]);P.Assemble(os.path.join(HERE,"notes.asm"),rom + ".new")
    data = bytearray(open(rom + ".new","rb").read().ljust(0x80000,b"\0"));os.remove(rom + ".new")
    table = b"".join(struct.pack(">8H",ch,period,volume,words,WAVES[w],adk,odd,0) for _,ch,period,volume,words,w,adk,odd in NOTES) + b"\xff\xff"
    data[0x1000:0x1000 + len(table)] = table;data[0x2000:0x4000] = memory;open(rom,"wb").write(data)
    seconds = (len(NOTES) * 42 + 100) / 50
    env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
    subprocess.run([ os.path.join(HERE,"../../../build/amiga"),"-rom",rom,"-speed","0","-frames",str(int(seconds * 50)),"-wav","ours.wav" ],cwd = OUT,env = env,capture_output = True,timeout = 60)
    if "-o" not in sys.argv or not os.path.exists(OUT + "/uae.wav"):                # FS-UAE's, through OpenAL's file driver
        open(OUT + "/alsoft.conf","w").write("[general]\ndrivers = wave\nfrequency = 48000\nchannels = stereo\nsample-type = int16\nhrtf = false\noutput-limiter = false\n[wave]\nfile = {0}/uae.wav\n".format(OUT))
        env = dict(os.environ,SDL_VIDEODRIVER = "offscreen",ALSOFT_CONF = OUT + "/alsoft.conf",ALSOFT_DRIVERS = "wave",LD_PRELOAD = os.path.join(P.OUT,"grab.so"),GRAB_SECONDS = str(int(seconds + 4)),GRAB_FILE = OUT + "/uae.ppm")
        subprocess.run([ "fs-uae","--base_dir=" + os.path.join(P.OUT,"uae"),"--amiga_model=A1200","--kickstart_file=" + rom,"--fullscreen=0","--stereo_separation=100","--volume=100","--floppy_drive_volume=0" ],env = env,cwd = OUT,capture_output = True,timeout = seconds + 40)
    both = []
    for f in ("ours.wav","uae.wav"):
        rate,a = Load(os.path.join(OUT,f)) if os.path.exists(os.path.join(OUT,f)) else (48000,np.zeros((48000,2)))
        s = Segments(rate,a);print(f,rate,"Hz,",len(s),"notes of",len(NOTES))
        r = []
        for x,y in s:
            part = a[x + rate // 20:y - rate // 20];part = part - part.mean(axis = 0);side = int(np.abs(part[:,1]).sum() > np.abs(part[:,0]).sum())
            r.append(Measure(part[:,side],rate) + (side,np.abs(part[:,1 - side]).max() / np.abs(part[:,side]).max()))
        both.append(r)
    ours,theirs = both;bad = 0
    print("{0:<24}{1:>10}{2:>10}{3:>9}{4:>8}{5:>8}   {6}".format("","should be","ours","error","level","FS-UAE","side"))
    for i,n in enumerate(NOTES):
        f,l,side = Expected(n)
        if i >= len(ours): print(n[0],"MISSING");bad += 1;continue
        o = ours[i];t = theirs[i] if len(theirs) == len(NOTES) else (0,0,0,0)
        error = o[0] / f - 1;isBad = abs(error) > 0.001 and not n[7] & 4 or o[2] != side;bad += isBad
        print("{0:<24}{1:>10.2f}{2:>10.2f}{3:>8.3f}%{4:>8.3f}{5:>8.3f}   {6}{7}  uae {8:.2f}".format(n[0],f,o[0],error * 100,o[1] / ours[0][1],t[1] / theirs[0][1] if t[1] else 0,"left " if o[2] == 0 else "right"," WRONG" if isBad else "",t[0]))
    print(bad,"wrong");sys.exit(bad != 0)
