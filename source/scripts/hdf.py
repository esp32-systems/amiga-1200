#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      hdf.py
#       Purpose :   List what is on an Amiga disk or hard drive partition, take files out, or make an empty HDF.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       hdf.py list <file>                  An ADF, or an HDF of one partition
#       hdf.py get <file> <name> <to>
#       hdf.py check <file>                 Every block's checksum, and every file's length
#       hdf.py new <file> <megabytes>       A partition
#       hdf.py drive <file> <megabytes>     All of a drive, with two partitions
#
import struct,sys

class Disk:
    def __init__(self,data,reserved = 2):
        self.data = data;self.isFFS = data[3] & 1;self.bad = []
        blocks = len(data) // 512
        if blocks != 1760: blocks = blocks // 32 * 32
        self.root = (blocks - 1 + reserved) // 2
    def Block(self,n,isChecked = True):
        b = struct.unpack(">128I",self.data[n * 512:n * 512 + 512])
        if isChecked and sum(b) & 0xFFFFFFFF: self.bad.append("block {0} has a wrong checksum".format(n))
        return b
    def Name(self,n): d = self.data[n * 512 + 432:n * 512 + 464];return d[1:1 + d[0]].decode("latin-1")
    def Walk(self,n = None,path = ""):
        for h in self.Block(n if n is not None else self.root)[6:78]:
            while h:
                b = self.Block(h);kind = b[127];name = path + self.Name(h)
                yield name,h,kind,b[81]
                if kind == 2: yield from self.Walk(h,name + "/")
                h = b[124]
    def File(self,h):
        b = self.Block(h);size = b[81];out = b""
        while True:
            for p in reversed(b[6:78]):
                if p == 0: continue
                if self.isFFS: out += self.data[p * 512:p * 512 + 512]
                else: d = self.Block(p);out += self.data[p * 512 + 24:p * 512 + 24 + d[3]]
            if b[126] == 0: break
            b = self.Block(b[126])
        return out[:size]

def Checked(words):                                                                 # A block of a drive's own, with its check
    words = words + [ 0 ] * (128 - len(words));words[2] = -sum(words[:64]) & 0xFFFFFFFF
    return bytearray(struct.pack(">128I",*words))

if __name__ == "__main__":
    what,file = sys.argv[1:3]
    if what in ("new","drive"):
        size = int(sys.argv[3]) << 20;data = bytearray(size)
        if what == "drive":
            heads,sectors = 4,40;cylinders = size // (heads * sectors * 512);none = 0xFFFFFFFF
            r = [ 0x5244534B,64,0,7,512,0x12,none,1 ] + [ none ] * 8 + [ cylinders,sectors,heads,1,cylinders,0,0,0,cylinders,cylinders,3,0,0,0,0,0,0,heads * sectors - 1,1,cylinders - 1,heads * sectors,0,2 ]
            data[:512] = Checked(r)
            half = cylinders // 2
            for i,(low,high) in enumerate(((1,half),(half + 1,cylinders - 1))):
                name = struct.unpack(">8I",(b"\3DH" + str(i).encode()).ljust(32,b"\0"))
                p = [ 0x50415254,64,0,7,2 if i == 0 else none,1 if i == 0 else 0,0,0,0 ] + list(name) + [ 0 ] * 15 + [ 16,128,0,heads,1,sectors,2,0,0,low,high,30,0,0x1FE00,0x7FFFFFFE,0,0x444F5303 ]
                data[512 * (i + 1):512 * (i + 2)] = Checked(p)
        open(file,"wb").write(data)
    else:
        d = Disk(open(file,"rb").read())
        if what == "list": print(d.Name(d.root) + " :");[ print("{0:>9} {1}".format("" if k == 2 else size,name)) for name,h,k,size in sorted(d.Walk()) ]
        if what == "get": [ open(sys.argv[4],"wb").write(d.File(h)) for name,h,k,size in d.Walk() if name.lower() == sys.argv[3].lower() ]
        if what == "check":
            n = 0
            for name,h,k,size in d.Walk():
                if k != 2 and k < 0x80000000: continue                              # (A link)
                if k != 2: n += 1;len(d.File(h)) == size or d.bad.append(name + " is too short")
            print("{0} files, {1} wrong".format(n,len(d.bad)));[ print("  " + b) for b in d.bad[:10] ];sys.exit(len(d.bad) != 0)
