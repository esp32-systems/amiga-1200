#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      directory.py
#       Purpose :   The directory drive : AmigaDOS's own commands use it, and the PC looks.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#   Each machine starts from an empty directory, copies all of its Workbench disk to it, and copies that again. Both have to be the
#   disk's files, byte for byte. Then it renames, protects, deletes and so on. Last, it starts from the Workbench it copied.
#   It needs the ROMs in build/roms, and the Workbench disks in disks/workbench.
#
import os,re,shutil,struct,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__),"../../.."))
OUT = os.path.join(ROOT,"build/scratch/directory")
MACHINES = [ ("1200","wb31-boot.adf"),("500","wb13-boot.adf") ]
SCRIPT = """failat 30
copy df0: sd0:wb all clone quiet
copy sd0:wb sd0:wb2 all clone quiet
makedir sd0:One
makedir sd0:One/Two
echo >sd0:One/plain "plain"
echo >"sd0:One/less<more>|100%41.txt" "awkward"
echo >sd0:One/dot. "dot"
echo >sd0:One/back\\slash "slash"
copy sd0:One/#? sd0:One/Two quiet
rename sd0:One/Two sd0:Moved
rename sd0:One/dot. sd0:Moved/DOT2.
filenote sd0:One/plain "A comment"
protect sd0:One/plain rwe
delete sd0:One/plain
delete sd0:One/back\\slash
delete sd0:One
echo >sd0:finished "yes"
"""
WANTED = { "One/plain":b"plain\n","One/less<more>|100%41.txt":b"awkward\n","Moved/plain":b"plain\n","Moved/dot.":b"dot\n","Moved/DOT2.":b"dot\n",
           "Moved/back\\slash":b"slash\n","Moved/less<more>|100%41.txt":b"awkward\n","finished":b"yes\n" }

def Disk(name):                                                                     # The files on an ADF, and its directories
    d = open(name,"rb").read();ffs = d[3] & 1
    def L(b,o): return struct.unpack(">l",d[b * 512 + o:b * 512 + o + 4])[0]
    files,dirs = {},set()
    def Content(b):
        size,out = L(b,324),b""
        while b:
            for i in range(L(b,8)):
                p = L(b,308 - i * 4)
                out += d[p * 512:p * 512 + 512] if ffs else d[p * 512 + 24:p * 512 + 24 + L(p,12)]
            b = L(b,504)
        return out[:size]
    def Walk(b,at):
        for i in range(72):
            e = L(b,24 + i * 4)
            while e:
                n = d[e * 512 + 432];path = at + d[e * 512 + 433:e * 512 + 433 + n].decode("latin1")
                if L(e,508) == 2: dirs.add(path);Walk(e,path + "/")
                elif L(e,508) == -3: files[path] = Content(e)
                e = L(e,496)
    Walk(880,"")
    return files,dirs

def Directory(top):                                                                 # The same, of a directory here
    files,dirs = {},set()
    Name = lambda s: re.sub("%([0-9A-F]{2})",lambda m: chr(int(m[1],16)),s)
    for where,ds,fs in os.walk(top):
        at = os.path.relpath(where,top);at = "" if at == "." else at + "/"
        dirs |= { Name(at + n) for n in ds }
        for f in fs:
            if f != ".amiga": files[Name(at + f)] = open(os.path.join(where,f),"rb").read()
    return files,dirs

def Start(where,machine,frames,*options):
    env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy")
    subprocess.run([ os.path.join(ROOT,"build/amiga"),"-storage",where,"-directory","1","-machine",machine,"-headless","-speed","0","-frames",str(frames),
                     "-screenshot",os.path.join(where,"picture.ppm"),*options ],cwd = where,env = env,stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL,timeout = 170)

def Run(what):
    machine,disk = what
    where = os.path.join(OUT,machine);drive = os.path.join(where,"amiga-1200/drive");said = []
    shutil.rmtree(where,ignore_errors = True);os.makedirs(drive + "/s")
    os.symlink(os.path.join(ROOT,"build/roms"),where + "/roms");shutil.copy(os.path.join(ROOT,"disks/workbench",disk),where)
    script = SCRIPT if machine == "1200" else re.sub("(?m)^(?=.)","df0:c/",SCRIPT)
    if machine == "1200": script = re.sub("(?m)^(?!echo|failat)(?=.)","df0:c/",script)
    open(drive + "/s/startup-sequence","w").write(script)
    Start(where,machine,13000,"-do","150:df0=" + disk)
    def Check(name,ok,why = ""): said.append((ok,"%-4s %-45s %s %s" % (machine,name,"ok" if ok else "FAILED","" if ok else why)))
    files,dirs = Disk(os.path.join(where,disk))
    for copy in ("wb","wb2"):
        got,made = Directory(os.path.join(drive,copy))
        wrong = [ f for f in files if got.get(f) != files[f] ] + sorted(set(got) - set(files)) + sorted(dirs - made)
        Check("%s : %d files, %d bytes" % (copy,len(files),sum(map(len,files.values()))),not wrong,str(wrong[:5]))
    got = { n:d for n,d in Directory(drive)[0].items() if not n.startswith(("wb/","wb2/","s/")) }
    Check("Names, renaming and deleting",got == WANTED,str(sorted(set(got.items()) ^ set(WANTED.items()))[:4]))
    extra = os.path.join(drive,"One/.amiga")
    text = open(extra).read() if os.path.exists(extra) else ""
    Check("Protection and a comment",text == "plain\t1\t-\tA comment\n",repr(text))
    shutil.move(drive + "/wb",where + "/software/amiga-1200/new");shutil.rmtree(drive);os.rename(where + "/software/amiga-1200/new",drive)
    sequence = [ os.path.join(d,f) for d,_,fs in os.walk(drive) for f in fs if f.lower() == "startup-sequence" ][0]
    text = open(sequence,encoding = "latin1").read()
    os.remove(sequence)                                                             # (It may be protected)
    last = [ l for l in text.splitlines() if l.strip() and not l.startswith(";") ][-1]
    open(sequence,"w",encoding = "latin1").write(text.replace(last,"echo >sys:started yes\n" + last) if "endcli" in last.lower() else text + "\necho >sys:started yes\n")
    Start(where,machine,6000)
    Check("Workbench starts from it",os.path.exists(drive + "/started"),"look at " + where + "/picture.ppm")
    return said

if __name__ == "__main__":
    with ThreadPoolExecutor() as pool: results = sum(pool.map(Run,MACHINES),[])
    for _,line in results: print(line)
    failed = sum(not ok for ok,_ in results)
    print("%d of %d failed" % (failed,len(results)))
    sys.exit(failed != 0)
