# *******************************************************************************************
#
#       Name :      patch.py
#       Purpose :   Correct Musashi where it isn't as Motorola's manual says, for the tests.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       python3 patch.py <Musashi's directory>          Before m68kmake is run
#
import re,sys

def change(name,pairs):
    path = sys.argv[1] + "/" + name
    text = open(path).read()
    for old,new,count in pairs:
        assert text.count(old) == count,(old,text.count(old))
        text = text.replace(old,new)
    open(path,"w").write(text)

source = open(sys.argv[1] + "/m68k_in.c").read()
#
#       PACK and UNPK in memory : the bytes are in the usual order, the high one at the lower address. Musashi's
#       are the other way round.
#
source,n = re.subn(r"src = \(\(src << 8\) \| m68ki_read_8\(ea_src\)\) \+ OPER_I_16\(\);","src = ((m68ki_read_8(ea_src) << 8) | src) + OPER_I_16();",source)
assert n > 0
start = 0
count = 0
while (start := source.find("M68KMAKE_OP(unpk, 16, ",start + 1)) >= 0:
    end = source.index("\n}\n",start)
    body = source[start:end]
    if "(src >> 8) & 0xff" in body and "src & 0xff)" in body:
        body = body.replace("(src >> 8) & 0xff","@").replace("src & 0xff)","(src >> 8) & 0xff)").replace("@","src & 0xff")
        source = source[:start] + body + source[end:]
        count += 1
assert count > 0
#
#       CAS2.W : only the low word of a register is loaded. Musashi extends the sign, by a bit that is An or Dn.
#
source,n = re.subn(r"BIT_1F\(word2\) \? \(uint\)MAKE_INT_16\(dest1\) : ","",source);assert n == 1
source,n = re.subn(r"BIT_F\(word2\) \? \(uint\)MAKE_INT_16\(dest2\) : ","",source);assert n == 1
#
#       CMP2 and CHK2 : the bounds can be signed or unsigned. Musashi's are always signed.
#
source,n = re.subn(r"FLAG_C = \(lower_bound <= upper_bound \? [^;]*;",
                   "FLAG_C = (((uint)lower_bound <= (uint)upper_bound)\n"           # (m68kmake cuts lines at 200)
                   "        ? ((uint)compare < (uint)lower_bound || (uint)compare > (uint)upper_bound)\n"
                   "        : ((uint)compare > (uint)upper_bound && (uint)compare < (uint)lower_bound)) << 8;",source)
print("CMP2 changed in",n,"places")
open(sys.argv[1] + "/m68k_in.c","w").write(source)
#
#       A bit field's offset of $80000000 : 7 - offset is too big for an int.
#
change("m68kcpu.h",[("ea + (offset >= 0 ? offset / 8 : -((7 - offset) / 8))","ea + (offset >> 3)",1)])
