#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      music.py
#       Purpose :   A game's tune, from ours and FS-UAE's, compared by what frequencies are in it.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       music.py directory [seconds]        : one in tests/games/build, made by games.py. 1 is the same, 0 is nothing like it.
#
import glob,os,subprocess,sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,HERE)
import notes
ROOT = os.path.normpath(os.path.join(HERE,"../../.."));P = notes.P
place = os.path.join(HERE,"../games/build",sys.argv[1]);seconds = int(sys.argv[2]) if len(sys.argv) > 2 else 40
disks = sorted(glob.glob(place + "/[1-4].adf"));out = os.path.join(notes.OUT,sys.argv[1])
ours = [ x for i,d in enumerate(disks) for x in ("-df{0}".format(i),"/" + os.path.basename(d)) ]
a = subprocess.Popen([ ROOT + "/build/amiga","-speed","0","-frames",str((seconds + 6) * 50),"-wav",out + "-ours.wav" ] + ours,cwd = place,env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"),stdout = subprocess.DEVNULL)
conf = out + ".conf";open(conf,"w").write("[general]\ndrivers = wave\nfrequency = 48000\nchannels = stereo\nsample-type = int16\nhrtf = false\noutput-limiter = false\n[wave]\nfile = {0}-uae.wav\n".format(out))
env = dict(os.environ,ALSOFT_CONF = conf,ALSOFT_DRIVERS = "wave",UAE_OPTIONS = "--stereo_separation=100 --volume=100")
b = subprocess.Popen([ os.path.join(HERE,"../games/uae.sh"),str(seconds + 6),out + ".ppm" ] + disks,env = env,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
a.wait();b.wait()
def Spectrum(name):                                                                 # Each 20ms, by thirds of an octave, on each side
    rate,d = notes.Load(name);n = 2048;hop = rate // 50;w = np.hanning(n);out = []
    edges = [ int(55 * 2 ** (i / 3) * n / rate) + 1 for i in range(26) ]
    for i in range(0,len(d) - n,hop):
        f = np.abs(np.fft.rfft((d[i:i + n] - d[i:i + n].mean(axis = 0)) * w[:,None],axis = 0))
        out.append([ np.log10(f[a:max(b,a + 1),s].sum() + 3000) for s in (0,1) for a,b in zip(edges,edges[1:]) ])
    return np.array(out)
x,y = Spectrum(out + "-ours.wav"),Spectrum(out + "-uae.wav");best = {}
for start in range(500,len(x) - 500,500):                                           # 10 seconds at a time, wherever it is in theirs
    s = x[start:start + 500];s = s - s.mean()
    if s.std() < 0.05: continue
    r = []
    for lag in range(0,len(y) - 500):
        t = y[lag:lag + 500];t = t - t.mean();r.append((s * t).sum() / (np.sqrt((s * s).sum() * (t * t).sum()) + 1e-9))
    print("{0} : {1:3d}s is most like theirs at {2:5.1f}s : {3:.3f}  (usually {4:.2f})".format(sys.argv[1],start // 50,int(np.argmax(r)) / 50,max(r),float(np.median(r))))
