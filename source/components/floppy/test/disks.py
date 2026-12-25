#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      disks.py
#       Purpose :   The floppy drives' MFM, by a coder and decoder of its own, and the archives.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
import gzip,io,os,random,shutil,struct,subprocess,sys,zipfile
from concurrent.futures import ThreadPoolExecutor

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),"build"))
random.seed(1)
WORDS,TRACK = 6400,11 * 512
wrong = 0

def Check(isRight,what):
    global wrong
    if not isRight: wrong += 1
    print("{0:<60} {1}".format(what,"right" if isRight else "WRONG"))

def Run(*args):
    r = subprocess.run([ "./disks" ] + [ str(a) for a in args ],capture_output = True,text = True)
    return r.returncode == 0 and "WRONG" not in r.stdout,(r.stdout + r.stderr[:1500]).strip()

#
#       Bits as strings : slow, and nothing like the C.
#
def Bits(data): return "".join("{0:08b}".format(b) for b in data)
def Bytes(bits): return bytes(int(bits[i:i + 8],2) for i in range(0,len(bits),8))
def Split(data): b = Bits(data);return b[0::2] + b[1::2]                            # The odd bits (7,5..), then the even
def Join(bits): h = len(bits) // 2;return Bytes("".join(a + b for a,b in zip(bits[:h],bits[h:])))
def Sum(bits):                                                                      # Of the longs' data bits, 16 each
    s = 0
    for i in range(0,len(bits),16): s ^= int(bits[i:i + 16],2)
    return "{0:032b}".format(s)

def Decode(mfm,track):
    raw,out,at = Bits(mfm),{},0
    for i in range(2,len(raw)):                                                     # Never two 1s together. Nor four 0s, but in the sync
        if raw[i - 1:i + 1] == "11": return "two 1s together, at bit {0}".format(i)
    if "00000" in raw: return "too long without a 1"
    sync = "{0:016b}".format(0x4489)
    while True:
        at = raw.find(sync,at)
        if at < 0: break
        while raw[at:at + 16] == sync: at += 16
        data = raw[at + 1:at + 1080 * 8:2]
        if len(data) < 1080 * 4: break
        info = Join(data[:32])
        if info[0] != 0xFF or info[1] != track: return "header {0}".format(info.hex())
        if data[160:192] != Sum(data[:160]): return "header's sum"
        if data[192:224] != Sum(data[224:224 + 4096]): return "data's sum, sector {0}".format(info[2])
        out[info[2]] = Join(data[224:224 + 4096])
    return b"".join(out[s] for s in range(11)) if len(out) == 11 else "{0} sectors".format(len(out))

def Encode(data,track,skip):                                                        # Its clocks, then all moved by some bits
    raw,last = "10" * (40 + skip),"0"
    def Add(bits):
        nonlocal raw,last
        out = []
        for b in bits: out.append(("1" if last == "0" and b == "0" else "0") + b);last = b
        raw += "".join(out)
    order = list(range(11));random.shuffle(order)
    for n,s in enumerate(order):
        Add("0" * 16);raw += "0100010010001001" * 2;last = "1"
        head = Split(bytes([ 0xFF,track,s,11 - n ])) + "0" * 128
        body = Split(data[s * 512:s * 512 + 512])
        Add(head + Sum(head) + Sum(body) + body)
    raw = raw[skip:]
    raw += "10" * WORDS
    return Bytes(raw[:WORDS * 16])

disk = b"".join(random.randbytes(TRACK) if t % 3 else bytes([ (0,0xFF,0x55,0xAA)[t % 4] ]) * TRACK for t in range(160))
open("in.adf","wb").write(disk)
new = bytearray(random.randbytes(901120))
open("new.mfm","wb").write(b"".join(Encode(new[t * TRACK:(t + 1) * TRACK],t,t % 16) for t in range(160)))

#
#       Archives, of all kinds, and damaged ones.
#
other = b"".join(random.choice(( b"Workbench ",b"\0" * 40,random.randbytes(30),b"abcabcabd" * 9 )) for i in range(60000))[:901120].ljust(901120,b"\0")
for name,method,level in (("packed.zip",zipfile.ZIP_DEFLATED,9),("quick.zip",zipfile.ZIP_DEFLATED,1),("stored.zip",zipfile.ZIP_STORED,None)):
    with zipfile.ZipFile(name,"w",method,compresslevel = level) as z:
        z.writestr("readme.txt","No disk");z.writestr("a/Disk 10.adz",gzip.compress(new));z.writestr("a/disk 9.ADF",other);z.writestr("a/Disk 1.adf",disk)
        z.comment = b"A comment at the end"
open("one.adz","wb").write(gzip.compress(other))

with ThreadPoolExecutor(8) as pool:
    jobs = { n : pool.submit(Run,*a) for n,a in { "read" : ("read","in.adf","out1.mfm",1),"quick" : ("read","in.adf","out8.mfm",8),"write" : ("write","in.adf","new.mfm","new.adf"),
             "signals" : ("signals","in.adf"),"packed" : ("unpack","packed.zip","packed"),"quick.zip" : ("unpack","quick.zip","quick"),"stored" : ("unpack","stored.zip","stored"),"adz" : ("unpack","one.adz","one") }.items() }
    results = { n : j.result() for n,j in jobs.items() }
for n,(ok,text) in results.items(): Check(ok,n + " : " + text.replace("\n"," ; ")[:1200])
for name in ("out1.mfm","out8.mfm"):
    mfm = open(name,"rb").read()
    bad = [ (t,d if isinstance(d,str) else "the data") for t in range(160) for d in [ Decode(mfm[t * WORDS * 2:(t + 1) * WORDS * 2],t) ] if d != disk[t * TRACK:(t + 1) * TRACK] ]
    Check(not bad,"{0} : 160 tracks decoded, {1} bad {2}".format(name,len(bad),bad[:3]))
Check(open("new.adf","rb").read() == new,"Written tracks, not on byte boundaries, in any order")
for n in ("packed","quick","stored"):
    Check([ open("{0}.{1}".format(n,i + 1),"rb").read() for i in range(3) ] == [ disk,other,bytes(new) ],n + ".zip's three disks")
Check(open("one.1","rb").read() == other,"one.adz's disk")
good = open("quick.zip","rb").read()                                                # Whatever is in them, it mustn't go outside its memory
def Damaged(n):
    r = random.Random(n);d = bytearray(good[:r.randrange(len(good))] if n % 4 == 0 else good)
    for i in range(r.choice([ 1,20,2000 ])): p = r.randrange(len(d)) if r.random() < 0.8 else max(0,len(d) - r.randrange(1,300));d[p] = r.randrange(256)
    name = "bad{0}.zip".format(n);open(name,"wb").write(d);text = Run("unpack",name)[1];os.remove(name)
    return "Sanitizer" in text or "runtime error" in text
with ThreadPoolExecutor(8) as pool: bad = sum(pool.map(Damaged,range(200)))
Check(bad == 0,"200 damaged ZIPs, {0} of them went wrong inside".format(bad))
sys.exit(wrong != 0)
