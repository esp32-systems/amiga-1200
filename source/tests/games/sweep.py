#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      sweep.py
#       Purpose :   Start all of the collection, and find those which stop, crash or show nothing.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       sweep.py [-a N] [-f FIRST] [-s SECONDS] [-m MACHINE] [-u] [-l LIST]
#           -a -f       Every Nth, from which
#           -l          Those in a file, a name on each line, instead (such as an earlier build/sweep/bad.txt)
#           -m          Which machine, 1200 or 500
#           -u          FS-UAE's beside each, the least alike first (with how much, 0 to 1)
#
#       Everything is pressed in turn : fire, the mouse's button, Return, space. The results are in build/sweep : results.txt,
#       bad.txt, and bad-1.png and on. The games are only read where they are, and their disks here are deleted after.
#
import argparse,glob,os,re,shutil,subprocess,sys,tempfile,time
from concurrent.futures import ThreadPoolExecutor
from PIL import Image,ImageDraw
import games as G
OUT = os.path.join(G.OUT,"sweep");SMALL = (200,113);PICTURES = 6
PRESS = "fire,lmb,key28,key2C"

def Presses(seconds): return ",".join("{0}:{1}".format(t,p) for t,p in zip(range(14,int(seconds),4),PRESS.split(",") * 100))

#
#       How alike two pictures' colours are, 0 to 1. (Where the picture is on the screen isn't quite the same.)
#
def Alike(a,b):
    def Colours(p):
        found = {}
        for n,(red,green,blue) in p.resize((160,90),0).getcolors(100000): c = (red >> 5,green >> 5,blue >> 5);found[c] = found.get(c,0) + n
        found.pop((0,0,0),None);return found                                    # (Black is mostly the edges)
    x,y = Colours(a),Colours(b);most = max(sum(x.values()),sum(y.values()))
    return 1 if most < 60 else sum(min(n,y.get(c,0)) for c,n in x.items()) / most

def Run(n,name,a):
    title = os.path.splitext(os.path.basename(name))[0];place = tempfile.mkdtemp(prefix = "g",dir = OUT);os.makedirs(place + "/software/amiga-1200")
    try:
        try: disks = G.Disks(name,place)
        except Exception as e: return n,title,"UNREADABLE",[],[]
        if not disks: return n,title,"NO ADF",[],[]
        G.Configure(place)
        frames = int(a.s * 50);every = frames // PICTURES;said = "ok"
        options = [ x for i,d in enumerate(disks[:4]) for x in ("-df{0}".format(i),"/" + d) ]
        try:
            r = subprocess.run([ G.ROOT + "/build/amiga","-machine",a.m,"-speed","0","-frames",str(frames + 1),"-every",str(every),"-screenshot","p","-do",G.InFrames(Presses(a.s)) ] + options,
                cwd = place,capture_output = True,timeout = 100,env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"))
            if r.returncode != 0: said = "CRASH {0}".format(r.returncode)
        except subprocess.TimeoutExpired: said = "TOO LONG"
        full = [ Image.open(f).convert("RGB") for f in sorted(glob.glob(place + "/p-*.ppm")) ]
        colours = [ len(p.resize((320,180),0).getcolors(100000)) for p in full ]
        if said == "ok" and all(c <= 2 for c in colours[-3:]): said = "BLANK"
        if said == "ok" and len(full) > 3 and full[-1].tobytes() == full[-2].tobytes() == full[-3].tobytes(): said = "STILL"
        theirs = []
        if a.u:
            times = [ int(a.s * (i + 1) / PICTURES) for i in range(PICTURES) ];o = place + "/u.ppm"
            subprocess.run([ os.path.join(G.HERE,"uae.sh"),",".join(map(str,times)),o ] + [ place + "/" + d for d in disks[:4] ],capture_output = True,timeout = a.s + 60,env = dict(os.environ,GRAB_DO = Presses(a.s),UAE_MODEL = a.m))
            theirs = [ Image.open(o + str(i + 1)).convert("RGB").resize(SMALL) for i in range(PICTURES) if os.path.exists(o + str(i + 1)) ]
            if theirs: said += " {0:.2f}".format(max(Alike(p,t) for p in full[-3:] for t in theirs[-3:]))
        return n,title,said,[ p.resize(SMALL) for p in full ],theirs
    except Exception as e: return n,title,"FAILED {0}".format(e),[],[]
    finally: shutil.rmtree(place,ignore_errors = True)

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("-a",type = int,default = 1);p.add_argument("-f",type = int,default = 0);p.add_argument("-s",type = float,default = 90);p.add_argument("-u",action = "store_true");p.add_argument("-l");p.add_argument("-m",default = "1200")
    p.add_argument("-w",default = "");p.add_argument("-j",type = int,default = 12);a = p.parse_args();os.makedirs(OUT,exist_ok = True)
    G.shutil.copy = lambda f,t : os.symlink(f,t)                                    # (Only a link in here, not a copy in disks/)
    G.DISKS = tempfile.mkdtemp(prefix = "links",dir = OUT)
    everything = [ n for n in G.Collection() if not re.search(r"[Dd]isk ?[2-9] of",n) ]
    names = everything[a.f::a.a]
    if a.l:
        want = [ l.split("\t")[-1].rstrip("\n") for l in open(a.l) if l.strip() ];names = [ n for w in want for n in everything if os.path.splitext(os.path.basename(n))[0] == w ]
    with ThreadPoolExecutor(a.j) as pool: results = sorted(pool.map(lambda x : Run(x[0],x[1],a),enumerate(names)))
    shutil.rmtree(G.DISKS,ignore_errors = True)
    open(OUT + "/results{0}.txt".format(a.w),"w").write("".join("{0}\t{1}\n".format(r[2],r[1]) for r in results))
    bad = [ r for r in results if r[2] != "ok" and r[2] != "NO ADF" ] if not a.u else results
    open(OUT + "/bad{0}.txt".format(a.w),"w").write("".join("{0}\t{1}\n".format(r[2],r[1]) for r in bad))
    if a.u: bad = results = sorted(results,key = lambda r : r[2].split()[-1])   # The least alike first
    kinds = {}
    for r in results: kinds[r[2].split()[0]] = kinds.get(r[2].split()[0],0) + 1
    print(len(results),"started :",kinds)
    for i in range(0,len(bad),24):
        each = SMALL[1] * (2 if a.u else 1) + 14;wide = SMALL[0] * PICTURES + 8
        sheet = Image.new("RGB",(wide * 2,each * 12),(40,40,60));draw = ImageDraw.Draw(sheet)
        for j,(n,title,said,ours,theirs) in enumerate(bad[i:i + 24]):
            x,y = (j % 2) * wide,(j // 2) * each;draw.text((x + 2,y),"{0} : {1}".format(said,title),fill = (255,220,0))
            for k,im in enumerate(ours[:PICTURES]): sheet.paste(im,(x + k * SMALL[0],y + 14))
            for k,im in enumerate(theirs): sheet.paste(im,(x + k * SMALL[0],y + 14 + SMALL[1]))
        sheet.save(OUT + "/bad{0}-{1}.png".format(a.w,i // 24 + 1))
