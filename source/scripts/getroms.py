# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Finds the Amiga's ROM in a directory, and copies it to where the emulator looks.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py <directory> [to]
#
#       It goes by what is in each file, not its name, so any copy will do. The second is build/roms/amiga-1200 if not
#       given, where the PC's emulator looks as well as in /systems/roms/amiga-1200 on its storage. "control.py roms" sends it from
#       there to the SD card. See documents/roms.md.
#
import hashlib,os,sys

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/amiga-1200")
ROMS = {                                                                        # SHA-256 of each
    "amiga-os-130.rom":"ee05862d8102a08436ac4056da7d549db31625c7d47b24dfb7b3c9a5c113ca53",
    "amiga-os-310-a1200.rom":"6d43840d4099a74170ea0f0425b6257c3891ebcaa39c4d1840075a9ab22b5707",
    "amiga-cd32.rom":"86c0f5e5db58da97c5d5e3df1767f0e317743ce8d68acf3feb4e40ff742b128f",
}
HALVES = [ "3586355514947b5ab48c8755dc004fab94f188b19e7bce491c8f9693499e830b","d964826432559994ffe329f643fd4e42dbbff313362d9434945725d7119cae87" ] # The CD32's, if it is two files
MOST = 0x100000 + 11                                                            # An encoded one is 11 bytes longer
CODED = b"AMIROMTYPE1"

if len(sys.argv) < 2 or not os.path.isdir(sys.argv[1]): sys.exit("getroms.py <directory> [to]")
target = sys.argv[2] if len(sys.argv) > 2 else TARGET
found,coded = {},[]
for directory,_,names in os.walk(sys.argv[1]):
    for name in names:
        path = os.path.join(directory,name)
        if not os.path.isfile(path) or os.path.getsize(path) > MOST: continue
        with open(path,"rb") as f: data = f.read()
        if data.startswith(CODED): coded.append(path)
        found[hashlib.sha256(data).hexdigest()] = data
if all(h in found for h in HALVES): found[ROMS["amiga-cd32.rom"]] = b"".join(found[h] for h in HALVES)
os.makedirs(target,exist_ok = True)
bad = 0
for name,sha in ROMS.items():
    if sha not in found:
        print("{0} isn't there".format(name));bad += 1
        continue
    with open(os.path.join(target,name),"wb") as f: f.write(found[sha])
for path in coded if bad else []: print("{0} is encoded, so it can't be used".format(path))
print("{0} of {1} ROMs, in {2}".format(len(ROMS) - bad,len(ROMS),os.path.normpath(target)))
sys.exit(1 if bad else 0)
