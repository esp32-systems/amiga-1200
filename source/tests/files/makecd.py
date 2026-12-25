# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      makecd.py
#       Purpose :   Make a CD32's CD from a directory, and WAV files for its music.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       makecd.py out.cue NAME directory trademark [music.wav ...]
#
#       The CD32 looks names up as if they were in order whatever their case, and wants capitals in the table of directories,
#       so programs that make CDs for a PC won't do.
#       It only starts a CD that has the trademark file, which is Commodore's, so it has to come from a CD. "" makes a CD without.
#       The WAV files are 44100Hz, 16 bit, stereo.
#
import os,struct,sys,wave

SECTOR = 2048

def both16(n): return struct.pack("<H",n)+struct.pack(">H",n)
def both32(n): return struct.pack("<L",n)+struct.pack(">L",n)
def sectors(n): return (n+SECTOR-1)//SECTOR
def bcd(n): return n//10*16+n%10
def text(s,size): return s.encode("latin1")[:size].ljust(size)

class Item:
    def __init__(self,path,name,parent):
        self.name,self.parent,self.at,self.number = name.encode("latin1"),parent or self,0,0
        self.isDirectory = os.path.isdir(path)
        self.items,self.data = [],b""
        if self.isDirectory:
            self.items = [Item(os.path.join(path,n),n,self) for n in sorted(os.listdir(path),key=str.upper)]
        else:
            with open(path,"rb") as f: self.data = f.read()
    def record(self,name = None):
        name = self.name if name is None else name
        size = len(self.data) if not self.isDirectory else self.sectors*SECTOR
        r = b"\0"+both32(self.at)+both32(size)+bytes([93,12,25,12,0,0,0,2 if self.isDirectory else 0,0,0])+both16(1)+bytes([len(name)])+name
        r += bytes(len(r)+1 & 1)
        return bytes([len(r)+1])+r
    def listing(self):
        out = b""
        for r in [self.record(b"\0"),self.parent.record(b"\1")]+[i.record() for i in self.items]:
            if len(out)%SECTOR+len(r) > SECTOR: out += bytes(-len(out)%SECTOR)      # One can't be in two sectors
            out += r
        return out+bytes(-len(out)%SECTOR)

def volume(name,directory,trademark):
    root = Item(directory,"\0",None)
    directories = [root]                                                            # In the path table's order : by depth
    for d in directories: directories += [i for i in d.items if i.isDirectory]
    for i,d in enumerate(directories): d.number,d.sectors = i+1,0
    for d in directories: d.sectors = len(d.listing())//SECTOR
    tableSize = sum(8+len(d.name)+len(d.name)%2 for d in directories)
    at = 18+2*sectors(tableSize)
    for d in directories: d.at = at;at += d.sectors
    files = [i for d in directories for i in d.items if not i.isDirectory]
    for f in files: f.at = at;at += sectors(len(f.data))
    trademarkAt = at;at += sectors(len(trademark))
    total = at+150                                                                  # (The drive reads on past the end)
    tables = []
    for order in "<",">":
        t = b""
        for d in directories: t += bytes([len(d.name),0])+struct.pack(order+"LH",d.at,d.parent.number)+d.name.upper()+bytes(len(d.name)%2)
        tables.append(t+bytes(-len(t)%SECTOR))
    v = b"\1CD001\1\0"+text("CDTV",32)+text(name,32)+bytes(8)+both32(total)+bytes(32)+both16(1)+both16(1)+both16(SECTOR)+both32(tableSize)
    v += struct.pack("<LL",18,0)+struct.pack(">LL",18+sectors(tableSize),0)+root.record(b"\0")
    v += text("",128*4+37*3)+(b"0"*16+b"\0")*4+b"\1\0"
    v = v.ljust(0x374,b"\0")
    if trademark: v += b"TM"+struct.pack(">H5L",20,0,trademarkAt,0,0,0)
    image = bytearray(total*SECTOR)
    def put(sector,data): image[sector*SECTOR:sector*SECTOR+len(data)] = data
    put(16,v);put(17,b"\xFFCD001\1");put(18,tables[0]);put(18+sectors(tableSize),tables[1])
    for d in directories: put(d.at,d.listing())
    for f in files: put(f.at,f.data)
    put(trademarkAt,trademark)
    return bytes(image)

def main(out,name,directory,trademark,*music):
    mark = b""
    if trademark:
        with open(trademark,"rb") as f: mark = f.read()
    base = os.path.splitext(out)[0]
    data = volume(name,directory,mark)
    if out.lower().endswith(".iso"):
        with open(out,"wb") as f: f.write(data)
        return
    with open(base+".bin","wb") as f:
        for n in range(len(data)//SECTOR):                                          # Whole sectors, but with no error correction
            t = n+150
            f.write(b"\0"+b"\xFF"*10+b"\0"+bytes([bcd(t//4500),bcd(t//75%60),bcd(t%75),1])+data[n*SECTOR:(n+1)*SECTOR]+bytes(288))
        lines = ['FILE "%s" BINARY' % os.path.basename(base+".bin"),"  TRACK 01 MODE1/2352","    INDEX 01 00:00:00"]
        at = len(data)//SECTOR
        for i,m in enumerate(music):
            with wave.open(m,"rb") as w:
                if (w.getframerate(),w.getsampwidth(),w.getnchannels()) != (44100,2,2): sys.exit(m+" isn't 44100Hz, 16 bit, stereo")
                sound = w.readframes(w.getnframes())
            sound = bytes(150*2352 if i == 0 else 0)+sound+bytes(-len(sound)%2352)
            f.write(sound)
            lines.append("  TRACK %02d AUDIO" % (i+2))
            start = at+(150 if i == 0 else 0)
            if i == 0: lines.append("    INDEX 00 %02d:%02d:%02d" % (at//4500,at//75%60,at%75))
            lines.append("    INDEX 01 %02d:%02d:%02d" % (start//4500,start//75%60,start%75))
            at += len(sound)//2352
    with open(out,"w") as f: f.write("\n".join(lines)+"\n")

if __name__ == "__main__":
    if len(sys.argv) < 5: sys.exit("makecd.py out.cue NAME directory trademark [music.wav ...]")
    main(*sys.argv[1:])
