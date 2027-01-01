#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      games.py
#       Purpose :   Start games without a window, several at once, and keep pictures of each.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       games.py [options] name ...         Those files whose names have that in them (or a file)
#           -s SECONDS      How long, of the Amiga's time (default 60)
#           -n PICTURES     How many of it (default 4)
#           -d "DO"         What to do : see main.c's -do, but in seconds. "20:fire,30:m10/5"
#           -o "OPTIONS"    More for the emulator, as "-turbo 2"
#           -c              drives as quick as real ones (default 8 times)
#           -u              FS-UAE's A1200 too, beneath
#           -w FILE         The sheet of pictures (default build/games.png)
#           -a N            Only every Nth of the collection
#
#       The games are copied to disks/ first (ignored by git), and only ever read from there. Each has its own storage, in build/.
#
import argparse,glob,os,re,shutil,subprocess,sys,time,zipfile
from concurrent.futures import ThreadPoolExecutor
from PIL import Image,ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE,"../../.."))
OUT = os.path.join(HERE,"build")
DISKS = os.path.join(ROOT,"disks")
GAMES = "/tmp/h/paulscottrobson/Games/Amiga"
SIZE = (400,225)

def Collection():
    names = []
    for d,_,files in os.walk(GAMES): names += [ os.path.join(d,f) for f in files if f.lower().endswith((".zip",".adf",".adz")) ]
    return sorted(names,key = lambda n : os.path.basename(n).lower())

def Find(want,everything):
    if os.path.isfile(want): return [ want ]
    return [ n for n in everything if want.lower() in os.path.basename(n).lower() ]

#
#       The disks of a game, in files called 1.adf and on. A game in several ZIPs is given by its first : the rest are found.
#
def Disks(name,to):
    local = os.path.join(DISKS,os.path.basename(name))
    if not os.path.exists(local): shutil.copy(name,local)
    files = [ local ]
    m = re.search(r"\(Disk (\d) of (\d)\)",name)
    if m is not None:
        files = []
        for i in range(1,int(m.group(2)) + 1):
            other = name[:m.start(1)] + str(i) + name[m.end(1):]
            place = os.path.join(DISKS,os.path.basename(other))
            if os.path.exists(other) and not os.path.exists(place): shutil.copy(other,place)
            if os.path.exists(place): files.append(place)
    disks = []
    for f in files:
        if f.lower().endswith(".zip"):
            with zipfile.ZipFile(f) as z:
                for i in sorted(( i for i in z.infolist() if i.filename.lower().endswith((".adf",".adz",".adf.gz")) ),key = lambda i : i.filename.lower()): disks.append((i.filename,z.read(i)))
        else: disks.append((f,open(f,"rb").read()))
    out = []
    for n,(f,data) in enumerate(disks):
        if data[:2] == b"\x1f\x8b":
            import gzip
            data = gzip.decompress(data)
        out.append("{0}.adf".format(n + 1));open(os.path.join(to,out[-1]),"wb").write(data)
    return out

#
#       One drive, and those that have a disk in : each takes chip memory from Kickstart, and old loaders go where another's would be.
#
def Configure(place,speed = 8):
    os.makedirs(place + "/systems/roms/amiga-1200",exist_ok = True)
    old = ROOT + "/build/roms/amiga-1200/amiga-os-130.rom"
    if os.path.exists(old) and not os.path.exists(place + "/systems/roms/amiga-1200/amiga-os-130.rom"): os.symlink(old,place + "/systems/roms/amiga-1200/amiga-os-130.rom")
    open(place + "/software/amiga-1200/amiga.cfg","w").write("drivespeed {0}\ndrives 1\n".format(speed))

def InFrames(do): return ",".join("{0}:{1}".format(int(float(d.split(":",1)[0]) * 50),d.split(":",1)[1]) for d in do.split(",")) if do else ""

def Run(name,a):
    title = os.path.splitext(os.path.basename(name))[0]
    place = os.path.join(OUT,re.sub(r"[^A-Za-z0-9]+","-",title));shutil.rmtree(place,ignore_errors = True);os.makedirs(place + "/software/amiga-1200")
    try: disks = Disks(name,place)
    except Exception as e: return title,[],"can't be read : {0}".format(e)
    if not disks: return title,[],"no ADF in it"
    Configure(place,1 if a.c else 8)
    frames = int(a.s * 50);every = max(1,frames // a.n)
    options = [ x for i,d in enumerate(disks[:4]) for x in ("-df{0}".format(i),"/" + d) ] + (["-do",InFrames(a.d)] if a.d else []) + a.o.split()
    began = time.time()
    try:
        r = subprocess.run([ ROOT + "/build/amiga","-speed","0","-frames",str(frames + 1),"-every",str(every),"-screenshot","p" ] + options,cwd = place,
                capture_output = True,text = True,timeout = 100,env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"))
        text = r.stdout + r.stderr
        said = "" if r.returncode == 0 else "ended with {0}".format(r.returncode)
    except subprocess.TimeoutExpired: text,said = "","took too long"
    open(place + "/log.txt","w").write(text)
    pictures = []
    for f in sorted(glob.glob(place + "/p-*.ppm")):
        im = Image.open(f);im.load();pictures.append(im);im.save(f[:-4] + ".png");os.remove(f)
    colours = [ len(p.resize((320,180),0).getcolors(100000)) for p in pictures ]
    if not said and all(c <= 2 for c in colours[-2:]): said = "BLANK"
    if len(pictures) > 1 and not said and pictures[-1].tobytes() == pictures[-2].tobytes(): said = "still"
    return title,[ p.resize(SIZE) for p in pictures[:a.n] ],"{0} {1} disks, {2:.0f}s".format(said,len(disks),time.time() - began).strip()

#
#       FS-UAE's, at real speed, pressing the same.
#
def Theirs(name,a):
    title = os.path.splitext(os.path.basename(name))[0]
    place = os.path.join(OUT,re.sub(r"[^A-Za-z0-9]+","-",title));out = os.path.join(place,"uae.ppm")
    disks = sorted(glob.glob(place + "/[0-9]*.adf"))[:4]
    times = [ int(a.s * (x + 1) / a.n) for x in range(a.n) ]
    subprocess.run([ os.path.join(HERE,"uae.sh"),",".join(str(t) for t in times),out ] + disks,capture_output = True,timeout = a.s + 60,env = dict(os.environ,GRAB_DO = a.d))
    files = [ out + (str(n + 1) if a.n > 1 else "") for n in range(a.n) ]
    return [ Image.open(f).convert("RGB").resize(SIZE) if os.path.exists(f) else None for f in files ]

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("-s",type = float,default = 60);p.add_argument("-n",type = int,default = 4);p.add_argument("-d",default = "");p.add_argument("-o",default = "")
    p.add_argument("-c",action = "store_true");p.add_argument("-u",action = "store_true");p.add_argument("-w",default = OUT + "/games.png");p.add_argument("-a",type = int,default = 0)
    p.add_argument("names",nargs = "*")
    a = p.parse_args()
    os.makedirs(OUT,exist_ok = True);os.makedirs(DISKS,exist_ok = True)
    everything = [ n for n in Collection() if not re.search(r"Disk [2-9] of",n) ]
    names = everything[::a.a] if a.a else list(dict.fromkeys(n for w in a.names for n in Find(w,everything)))
    if os.path.exists(a.w): os.remove(a.w)                                         # (Or the last one could be taken for this)
    with ThreadPoolExecutor(8) as pool: results = list(pool.map(lambda n : Run(n,a),names))
    if a.u:
        with ThreadPoolExecutor(6) as pool: theirs = list(pool.map(lambda n : Theirs(n,a),names))
    rows = 2 if a.u else 1
    sheet = Image.new("RGB",(SIZE[0] * a.n,(SIZE[1] * rows + 16) * len(results)));draw = ImageDraw.Draw(sheet)
    for y,(title,pictures,said) in enumerate(results):
        top = y * (SIZE[1] * rows + 16)
        print("{0:<60} {1}".format(title[:60],said))
        draw.text((4,top + 2),title + " : " + said,fill = (255,220,0))
        for x,im in enumerate(pictures): sheet.paste(im,(x * SIZE[0],top + 16))
        for x,im in enumerate(theirs[y] if a.u else []):
            if im is not None: sheet.paste(im,(x * SIZE[0],top + 16 + SIZE[1]))
    if results: sheet.save(a.w)
