#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      generate.py
#       Purpose :   Writes the 68020's handlers and decoding patterns.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 generate.py <include directory> <src directory>
#
#       Writes include/cpu_handlers.h (a C function for each instruction, size and addressing mode : the registers
#       are taken from the opcode as it runs) and src/cpu_patterns.c (which opcodes each is for, its name, and how to
#       show it). Both are committed : a build doesn't run this. It is made from the QL project's, for the 68000.
#
#       The C uses the names in cpu_execute.h. The cycles are the 68020's with the instruction in its cache, roughly.
#       Reaching chip RAM, and fetching words that aren't in the cache, are added as it runs.
#
#       The same file makes the 68000's : cpu_68000.c includes it with other macros. NEXT's third figure is the 68000's
#       cycles, from Motorola's tables, with all of its reads and writes in them. Instructions it hasn't got have 0.
#
# *******************************************************************************************
# *******************************************************************************************

import re,sys,os

MODE = { "Dn":(0,None),"An":(1,None),"AI":(2,None),"PI":(3,None),"PD":(4,None),"DI":(5,None),
         "IX":(6,None),"AW":(7,0),"AL":(7,1),"PCDI":(7,2),"PCIX":(7,3),"IMM":(7,4) }

ALL = ["Dn","An","AI","PI","PD","DI","IX","AW","AL","PCDI","PCIX","IMM"]
DATA = [m for m in ALL if m != "An"]
ALTERABLE = ["Dn","An","AI","PI","PD","DI","IX","AW","AL"]
DATAALT = ["Dn","AI","PI","PD","DI","IX","AW","AL"]
MEMALT = ["AI","PI","PD","DI","IX","AW","AL"]
CONTROL = ["AI","DI","IX","AW","AL","PCDI","PCIX"]
CTRLALT = ["AI","DI","IX","AW","AL"]
#
#       Cycles to work out an address and read it ; how many more words it has ; and to write a MOVE's destination.
#
EACYCLES = { "Dn":0,"An":0,"AI":4,"PI":4,"PD":5,"DI":5,"IX":5,"AW":4,"AL":5,"PCDI":5,"PCIX":5,"IMM":0 }
ADDRESSCYCLES = { "AI":2,"PI":2,"PD":2,"DI":2,"IX":4,"AW":2,"AL":4,"PCDI":2,"PCIX":4 }
WRITECYCLES = { "Dn":0,"AI":2,"PI":2,"PD":3,"DI":3,"IX":5,"AW":2,"AL":4 }

def words(mode,size):
    return { "DI":1,"IX":1,"AW":1,"AL":2,"PCDI":1,"PCIX":1,"IMM":2 if size == "l" else 1 }.get(mode,0)

BITS = { "b":8,"w":16,"l":32 }
MASK = { "b":"0xFFu","w":"0xFFFFu","l":"0xFFFFFFFFu" }

def eafield(mode):                                                              # The fixed bits, and the free ones
    m,r = MODE[mode]
    return ((m << 3) | r,0) if m == 7 else (m << 3,7)

def movedestfield(mode):                                                        # The same, for MOVE's destination
    m,r = MODE[mode]
    return ((m << 6) | (r << 9),0) if m == 7 else (m << 6,7 << 9)

def step(size,reg):
    return { "b":"BSTEP({0})".format(reg),"w":"2","l":"4" }[size]
#
#       C to work out an address into ea.
#
def address(mode,reg,size):
    return { "AI":["ea = AREG({0});".format(reg)],
             "PI":["ea = AREG({0});AREG({0}) = ea + {1};".format(reg,step(size,reg))],
             "PD":["ea = AREG({0}) - {1};AREG({0}) = ea;".format(reg,step(size,reg))],
             "DI":["ea = AREG({0}) + (uint32_t)(int32_t)(int16_t)F16();".format(reg)],
             "IX":["ea = INDEX(AREG({0}));".format(reg)],
             "AW":["ea = (uint32_t)(int32_t)(int16_t)F16();"],
             "AL":["ea = F32();"],
             "PCDI":["ea = PCOF(pc);ea += (uint32_t)(int32_t)(int16_t)F16();"],
             "PCIX":["ea = INDEX(PCOF(pc));"] }[mode]

def rd(size,a):
    return "RD{0}({1})".format(BITS[size],a)

def wr(size,a,value):
    return "WR{0}({1},{2});".format(BITS[size],a,value)

def dreg(size,reg):
    return { "b":"DREG8({0})","w":"DREG16({0})","l":"DREG({0})" }[size].format(reg)
#
#       C to read an operand into var, with nothing above its size.
#
def read(mode,reg,size,var):
    if mode == "Dn":
        return ["{0} = {1};".format(var,dreg(size,reg))]
    if mode == "An":
        return ["{0} = AREG({1}){2};".format(var,reg,"" if size == "l" else " & 0xFFFF")]
    if mode == "IMM":
        return ["{0} = {1};".format(var,{ "b":"F16() & 0xFF","w":"F16()","l":"F32()" }[size])]
    return address(mode,reg,size) + ["{0} = {1};".format(var,rd(size,"ea"))]

def write(mode,reg,size,value):                                                 # (A memory one's ea is already there.)
    if mode == "Dn":
        return ["{0} = {1};".format(dreg(size,reg),value)]
    return [wr(size,"ea",value)]

def first(mode,size):                                                           # A 68000 reads what CLR, Scc and MOVE from SR write to
    return [] if mode == "Dn" else ["FIRST({0});".format(BITS[size])]

def top(size,value):                                                            # Moved to the top of a register, and back
    return value if size == "l" else "({0} << {1})".format(value,32 - BITS[size])

def back(size,value):
    return value if size == "l" else "({0} >> {1})".format(value,32 - BITS[size])

def signextend(size,value):
    return { "b":"(uint32_t)(int32_t)(int8_t)({0})","w":"(uint32_t)(int32_t)(int16_t)({0})","l":"({0})" }[size].format(value)

# *******************************************************************************************
#
#                                   Handlers and patterns
#
# *******************************************************************************************

handlers = []                                                                   # (C name, name, lines, format, hot)
patterns = []                                                                   # (match, free, handler, name)
names = []

DECLARE = [ ("ea","uint32_t ea;"),("src","uint32_t src;"),("dst","uint32_t dst;"),("res","uint32_t res;"),
            ("ry","const uint32_t ry = op & 7;"),("rx","const uint32_t rx = (op >> 9) & 7;"),
            ("base","uint32_t base;"),("cnt","uint32_t cnt;"),("ext","uint32_t ext;") ]
#
#       A handler's disassembly is a format : text, with these (each % and two characters) for what comes from the
#       opcode and what follows it, which src/cpu_disassemble.c turns into text, in order.
#
#           %Dy %Dx %Ay %Ax     Dn, An : register bits 0-2 (y) or 9-11 (x)
#           %-y %-x %+y %+x     -(An), (An)+
#           %Py                 (d16,An), An bits 0-2 (MOVEP)
#           %Eb %Ew %El         the effective address in bits 0-5, of that size
#           %Fb %Fw %Fl         the effective address in bits 6-11 (MOVE's destination)
#           %Ib %Iw %Il         an immediate, of that size
#           %q9                 1-8 from bits 9-11
#           %q3                 BKPT's, bits 0-2
#           %Qb                 the byte in bits 0-7 (MOVEQ)
#           %Jb %Jw %Jl         a branch's target : bits 0-7, a word after, a long after
#           %Tv                 bits 0-3 (TRAP)
#           %Km                 read a word, and keep it. Then, from it :
#           %Ln %Lr             a list of registers, as it is or reversed
#           %rR %rq %rh %ru %rc bits 12-15 as Dn or An, 12-14 as Dn, 0-2 as Dn, 6-8 as Dn, 0-11 as a control register
#           %rf                 a bit field's {offset:width}
#
#
#       The 68000's cycles, by the handler's name, or None if it hasn't the instruction. Shifts, MOVEM and MULU add more as they
#       run. DIVU and DIVS are an average.
#
OLDEA = { "Dn":(0,0),"An":(0,0),"AI":(4,8),"PI":(4,8),"PD":(6,10),"DI":(8,12),"IX":(10,14),"AW":(8,12),"AL":(12,16),"PCDI":(8,12),"PCIX":(10,14),"IMM":(4,8) }
OLDADDRESS = { "AI":0,"DI":4,"IX":8,"AW":4,"AL":8,"PCDI":4,"PCIX":8 }               # LEA's, less 4
OLDSIMPLE = { "MOVEQ":4,"SWAP":4,"EXTW":4,"EXTL":4,"EXG_DD":6,"EXG_AA":6,"EXG_DA":6,"NOP":4,"RESET":132,"STOP":4,"TRAPV":4,"TRAP":0,"MOVEtoUSP":4,
              "MOVEfromUSP":4,"RTS":16,"RTR":20,"RTE":20,"LINKW":16,"UNLK":12,"BRA_b":10,"BRA_w":10,"BSR_b":18,"BSR_w":18 }

def old(cname):
    n = cname[1:]
    if n in OLDSIMPLE: return OLDSIMPLE[n]
    p = n.split("_");op = p[0];rest = p[1:]
    if op.startswith("BF") or op in ("CAS","CAS2","CHK2","MULL","DIVL","PACK","UNPK","MOVES","MOVECfrom","MOVECto","MOVEfromCCR","BKPT","RTD","LINKL","EXTBL"): return None
    if op.startswith("TRAP"): return None
    if op.startswith("DB"): return 12
    if op[0] == "B" and op[1:] in CCNAMES: return { "b":8,"w":12,"l":None }[rest[0]]
    if op in ("BRA","BSR"): return None                                         # (Their longs)
    if op.endswith("ItoCCR") or op.endswith("ItoSR"): return 20
    size = rest[0] if rest and rest[0] in ("b","w","l") else "w"
    if rest and rest[0] in ("b","w","l"): rest = rest[1:]
    isLong = size == "l"
    def ea(mode): return OLDEA[mode][isLong]
    if op == "MOVE":
        to = "AI" if rest[1] == "PD" else rest[1]                               # (Writing to -(An) is no slower.)
        return 4 + ea(rest[0]) + ea(to)
    if op == "MOVEA": return 4 + ea(rest[0])
    if op == "MOVEP": return 24 if isLong else 16
    if op == "MOVEM": return (8 if rest[0] == "tomem" else 12) + (6 if rest[1] in ("IX","PCIX") else OLDADDRESS.get(rest[1],0))
    if op in ("ADDX","SUBX"): return (8 if isLong else 4) if rest[0] == "Dn" else (30 if isLong else 18)
    if op in ("ABCD","SBCD"): return 6 if rest[0] == "Dn" else 18
    if op == "CMPM": return 20 if isLong else 12
    if op in ("ADDA","SUBA"): return 4 + 4 + ea(rest[0]) if not isLong else (8 if rest[0] in ("Dn","An","IMM") else 6) + ea(rest[0])
    if op == "CMPA": return 6 + ea(rest[0])
    if op in ("ADD","SUB","AND","OR","EOR","CMP"):
        if op == "EOR" and rest[1] == "Dn": return 8 if isLong else 4
        if rest[1] != "Dn": return (12 if isLong else 8) + ea(rest[1])
        if not isLong: return 4 + ea(rest[0])
        return (6 if op == "CMP" or rest[0] not in ("Dn","An","IMM") else 8) + ea(rest[0])
    if op in ("ADDI","SUBI","ANDI","ORI","EORI","CMPI"):
        if rest[0] in ("PCDI","PCIX"): return None
        if rest[0] == "Dn": return ((14 if op == "CMPI" else 16) if isLong else 8)
        return ((12 if isLong else 8) if op == "CMPI" else (20 if isLong else 12)) + ea(rest[0])
    if op in ("ADDQ","SUBQ"):
        if rest[0] == "An": return 8
        return ((8 if isLong else 4) if rest[0] == "Dn" else (12 if isLong else 8)) + ea(rest[0])
    if op == "MULU" or op == "MULS": return 38 + OLDEA[rest[0]][0]
    if op == "DIVU": return 132 + OLDEA[rest[0]][0]
    if op == "DIVS": return 150 + OLDEA[rest[0]][0]
    if op == "TST": return None if rest[0] in ("An","PCDI","PCIX","IMM") else 4 + ea(rest[0])
    if op in ("NEGX","CLR","NEG","NOT"): return ((6 if isLong else 4) if rest[0] == "Dn" else (12 if isLong else 8)) + ea(rest[0])
    if op == "TAS": return 4 if rest[0] == "Dn" else 10 + OLDEA[rest[0]][0]
    if op == "NBCD": return 6 if rest[0] == "Dn" else 8 + OLDEA[rest[0]][0]
    if op[0] == "S" and op[1:] in CCNAMES: return 4 if rest[0] == "Dn" else 8 + OLDEA[rest[0]][0]
    if op in SHIFTCYCLES:                                                       # (cname has mem, or a size)
        return 8 + OLDEA[rest[1]][0] if rest[0] == "mem" else (8 if isLong else 6)
    if op in ("BTST","BCHG","BCLR","BSET"):
        more = 4 if rest[0] == "imm" else 0
        if rest[1] == "Dn": return { "BTST":6,"BCHG":6,"BCLR":8,"BSET":6 }[op] + more           # (And 2 for bits 16 to 31)
        if rest[1] == "IMM": return 10
        return (4 if op == "BTST" else 8) + more + OLDEA[rest[1]][0]
    if op == "LEA": return { "IX":12,"PCIX":12 }.get(rest[0],4 + OLDADDRESS[rest[0]])
    if op == "PEA": return { "IX":20,"PCIX":20 }.get(rest[0],12 + OLDADDRESS[rest[0]])
    if op == "JMP": return { "AI":8,"DI":10,"IX":14,"AW":10,"AL":12,"PCDI":10,"PCIX":14 }[rest[0]]
    if op == "JSR": return { "AI":16,"DI":18,"IX":22,"AW":18,"AL":20,"PCDI":18,"PCIX":22 }[rest[0]]
    if op in ("MOVEtoCCR","MOVEtoSR"): return 12 + OLDEA[rest[0]][0]
    if op == "MOVEfromSR": return 6 if rest[0] == "Dn" else 8 + OLDEA[rest[0]][0]
    if op == "CHK": return None if isLong else 10 + OLDEA[rest[0]][0]
    raise ValueError(cname)

def add(name,cname,matches,lines,cycles,count,dis,end = "NEXT",slow = False):
    body = []
    text = "\n".join(lines)
    for var,declaration in DECLARE:
        if re.search(r"\b" + var + r"\b",text):
            body.append(declaration)
    body += lines
    if end == "NEXT":
        body.append("NEXT({0},{1},{2});".format(cycles,count + 1,old(cname) or 0))
    elif end == "LEAVE":
        body.append("TAKE({0},{1});LEAVE();".format(cycles,old(cname) or 0))
    handlers.append((cname,name,body,dis,slow))
    number = len(handlers)                                                      # (0 is illegal.)
    if name not in names:
        names.append(name)
    for match,free in matches:
        assert match & free == 0,cname
        patterns.append((match,free,number,name,old(cname) is not None))

def cid(*parts):
    return "_" + "_".join(str(p) for p in parts if p != "")

def sizebits(size):
    return { "b":0,"w":1,"l":2 }[size]

CONDITIONS = [ "1","0","!c->fc && c->fz","c->fc || !c->fz","!c->fc","c->fc","c->fz","!c->fz","c->fv >= 0","c->fv < 0",
               "c->fn >= 0","c->fn < 0","(c->fn ^ c->fv) >= 0","(c->fn ^ c->fv) < 0",
               "c->fz && (c->fn ^ c->fv) >= 0","!c->fz || (c->fn ^ c->fv) < 0" ]
CCNAMES = [ "T","F","HI","LS","CC","CS","NE","EQ","VC","VS","PL","MI","GE","LT","GT","LE" ]
BCCNAMES = [ "ra","sr" ] + [ n.lower() for n in CCNAMES[2:] ]                    # Bcc : 0 is BRA, 1 BSR

# *******************************************************************************************
#
#                                   MOVE, MOVEA, MOVEQ
#
# *******************************************************************************************

def genmove():
    for size,line in (("b",1),("l",2),("w",3)):
        for src in ALL:
            if src == "An" and size == "b":
                continue
            sm,sf = eafield(src)
            for dst in DATAALT:
                dm,df = movedestfield(dst)
                lines = read(src,"ry",size,"src") + ["LOGIC({0});".format(top(size,"src"))]
                if dst != "Dn":
                    lines += address(dst,"rx",size)
                lines += write(dst,"rx",size,"src")
                add("MOVE."+size,cid("MOVE",size,src,dst),[((line << 12) | sm | dm,sf | df)],lines,
                    2 + EACYCLES[src] + WRITECYCLES[dst] - (6 if EACYCLES[src] and dst != "Dn" else 0),words(src,size) + words(dst,size),"move.{0} %E{0},%F{0}".format(size))
            if size != "b":
                add("MOVEA."+size,cid("MOVEA",size,src),[((line << 12) | sm | (1 << 6),sf | (7 << 9))],
                    read(src,"ry",size,"src") + ["AREG(rx) = {0};".format(signextend(size,"src"))],
                    2 + EACYCLES[src],words(src,size),"movea.{0} %E{0},%Ax".format(size))
    add("MOVE.q","_MOVEQ",[(0x7000,0x0EFF)],["src = (uint32_t)(int32_t)(int8_t)op;","DREG(rx) = src;","LOGIC(src);"],2,0,"moveq %Qb,%Dx")

# *******************************************************************************************
#
#               ADD SUB CMP AND OR EOR, their A, I, Q and X forms, MUL, DIV
#
# *******************************************************************************************

#
#       C for res = dst op src, with the flags. The value to write is given as well.
#
def operation(op,size):
    if op in ("ADD","SUB"):
        return ["res = {0}({1},{2});".format(op,top(size,"src"),top(size,"dst"))],back(size,"res")
    sym = { "AND":"&","OR":"|","EOR":"^" }[op]
    return ["res = src {0} dst;".format(sym),"LOGIC({0});".format(top(size,"res"))],"res"

def compare(size):
    return ["CMP({0},{1});".format(top(size,"src"),top(size,"dst"))]

def genarithmetic():
    for op,line in (("ADD",0xD),("SUB",0x9),("CMP",0xB),("AND",0xC),("OR",0x8)):
        for size in "bwl":
            for src in (ALL if op in ("ADD","SUB","CMP") else DATA):            # <ea>,Dn
                if src == "An" and size == "b":
                    continue
                sm,sf = eafield(src)
                lines = read(src,"ry",size,"src") + ["dst = {0};".format(dreg(size,"rx"))]
                if op == "CMP":
                    lines += compare(size)
                else:
                    work,value = operation(op,size)
                    lines += work + write("Dn","rx",size,value)
                add(op+"."+size,cid(op,size,src,"Dn"),[((line << 12) | (sizebits(size) << 6) | sm,sf | (7 << 9))],lines,
                    2 + EACYCLES[src],words(src,size),"{0}.{1} %E{1},%Dx".format(op.lower(),size))
            if op != "CMP":                                                     # Dn,<ea>
                for dst in MEMALT:
                    dm,df = eafield(dst)
                    work,value = operation(op,size)
                    add(op+"."+size,cid(op,size,"Dn",dst),[((line << 12) | ((4 + sizebits(size)) << 6) | dm,df | (7 << 9))],
                        ["src = {0};".format(dreg(size,"rx"))] + read(dst,"ry",size,"dst") + work + write(dst,"ry",size,value),
                        1 + EACYCLES[dst],words(dst,size),"{0}.{1} %Dx,%E{1}".format(op.lower(),size))
        if op in ("ADD","SUB","CMP"):                                           # ADDA SUBA CMPA
            for size,opmode in (("w",3),("l",7)):
                for src in ALL:
                    sm,sf = eafield(src)
                    lines = read(src,"ry",size,"src")
                    if size == "w":
                        lines += ["src = (uint32_t)(int32_t)(int16_t)src;"]
                    lines += ["dst = AREG(rx);","CMP(src,dst);"] if op == "CMP" else ["AREG(rx) {0}= src;".format("+" if op == "ADD" else "-")]
                    add(op+"A."+size,cid(op+"A",size,src),[((line << 12) | (opmode << 6) | sm,sf | (7 << 9))],lines,
                        (4 if op == "CMP" else 2) + EACYCLES[src],words(src,size),"{0}a.{1} %E{1},%Ax".format(op.lower(),size))
    for size in "bwl":                                                          # EOR Dn,<ea>
        for dst in DATAALT:
            dm,df = eafield(dst)
            work,value = operation("EOR",size)
            add("EOR."+size,cid("EOR",size,"Dn",dst),[(0xB000 | ((4 + sizebits(size)) << 6) | dm,df | (7 << 9))],
                ["src = {0};".format(dreg(size,"rx"))] + read(dst,"ry",size,"dst") + work + write(dst,"ry",size,value),
                (2 if dst == "Dn" else 1) + EACYCLES[dst],words(dst,size),"eor.{0} %Dx,%E{0}".format(size))
    for op,bits in (("OR",0x0000),("AND",0x0200),("SUB",0x0400),("ADD",0x0600),("EOR",0x0A00),("CMP",0x0C00)):
        for size in "bwl":                                                      # Immediates
            for dst in DATAALT + (["PCDI","PCIX"] if op == "CMP" else []):
                dm,df = eafield(dst)
                lines = read("IMM","",size,"src") + read(dst,"ry",size,"dst")
                if op == "CMP":
                    lines += compare(size)
                else:
                    work,value = operation(op,size)
                    lines += work + write(dst,"ry",size,value)
                add(op+"."+size,cid(op+"I",size,dst),[(bits | (sizebits(size) << 6) | dm,df)],lines,
                    (2 if dst == "Dn" or op == "CMP" else 1) + EACYCLES[dst],words("IMM",size) + words(dst,size),
                    "{0}i.{1} %I{1},%E{1}".format(op.lower(),size))
    for op,bits,sym in (("OR",0x0000,"|"),("AND",0x0200,"&"),("EOR",0x0A00,"^")):  # To CCR and SR
        add(op+"ItoCCR",cid(op+"ItoCCR"),[(bits | 0x3C,0)],
            ["src = F16() & 0xFF;","dst = CPUGetSR();","CPUSetSR((dst & 0xFF00) | ((dst {0} src) & 0xFF));".format(sym)],12,1,
            "{0}i %Ib,CCR".format(op.lower()),slow = True)
        add(op+"ItoSR",cid(op+"ItoSR"),[(bits | 0x7C,0)],
            ["PRIVILEGED();","src = F16();","CPUSetSR(CPUGetSR() {0} src);".format(sym)],12,1,"{0}i %Iw,SR".format(op.lower()),"LEAVE",True)
    for op,bits in (("ADD",0x5000),("SUB",0x5100)):                             # ADDQ SUBQ
        for size in "bwl":
            for dst in ALTERABLE:
                if dst == "An" and size == "b":
                    continue
                dm,df = eafield(dst)
                lines = ["src = ((rx - 1) & 7) + 1;"]                           # 0 is 8
                if dst == "An":
                    lines += ["AREG(ry) {0}= src;".format("+" if op == "ADD" else "-")]
                else:
                    work,value = operation(op,size)
                    lines += read(dst,"ry",size,"dst") + work + write(dst,"ry",size,value)
                add(op+"."+size,cid(op+"Q",size,dst),[(bits | (sizebits(size) << 6) | dm,df | (7 << 9))],lines,
                    (2 if dst in ("Dn","An") else 1) + EACYCLES[dst],words(dst,size),"{0}q.{1} %q9,%E{1}".format(op.lower(),size))
    for op,line in (("ADDX",0xD),("SUBX",0x9)):
        for size in "bwl":
            work = ["res = {0}({1},{2},{3});".format(op,top(size,"src"),top(size,"dst"),32 - BITS[size])]
            add(op+"."+size,cid(op,size,"Dn"),[((line << 12) | 0x100 | (sizebits(size) << 6),0x0E07)],
                read("Dn","ry",size,"src") + read("Dn","rx",size,"dst") + work + write("Dn","rx",size,back(size,"res")),
                2,0,"{0}.{1} %Dy,%Dx".format(op.lower(),size))
            add(op+"."+size,cid(op,size,"PD"),[((line << 12) | 0x108 | (sizebits(size) << 6),0x0E07)],
                read("PD","ry",size,"src") + read("PD","rx",size,"dst") + work + write("PD","rx",size,back(size,"res")),
                12,0,"{0}.{1} %-y,%-x".format(op.lower(),size))
    for op,line in (("ABCD",0xC),("SBCD",0x8)):
        add(op,cid(op,"Dn"),[((line << 12) | 0x100,0x0E07)],["DREG8(rx) = _{0}(c,DREG8(ry),DREG8(rx));".format(op)],4,0,"{0} %Dy,%Dx".format(op.lower()))
        add(op,cid(op,"PD"),[((line << 12) | 0x108,0x0E07)],
            read("PD","ry","b","src") + read("PD","rx","b","dst") + ["res = _{0}(c,src,dst);".format(op),"WR8(ea,res);"],16,0,"{0} %-y,%-x".format(op.lower()))
    for size in "bwl":
        add("CMP."+size,cid("CMPM",size),[(0xB108 | (sizebits(size) << 6),0x0E07)],
            read("PI","ry",size,"src") + read("PI","rx",size,"dst") + compare(size),9,0,"cmpm.{0} %+y,%+x".format(size))
    for op,bits,cycles in (("MULU",0xC0C0,27),("MULS",0xC1C0,27),("DIVU",0x80C0,44),("DIVS",0x81C0,56)):
        for src in DATA:
            sm,sf = eafield(src)
            lines = read(src,"ry","w","src")
            if op == "MULU":
                lines += ["TAKE(0,2 * __builtin_popcount(src));","res = src * DREG16(rx);","DREG(rx) = res;","LOGIC(res);"]
            elif op == "MULS":
                lines += ["TAKE(0,2 * __builtin_popcount((src ^ (src << 1)) & 0xFFFF));","res = (uint32_t)((int32_t)(int16_t)src * (int32_t)(int16_t)DREG16(rx));","DREG(rx) = res;","LOGIC(res);"]
            else:
                lines += ["if (UNLIKELY(!_{0}(c,src,&DREG(rx)))) {{ EXCEPTION(5,2,PCOF(pc),PCOF(start));LEAVE(); }}".format(op)]
                lines = ["const uint16_t *start = pc - 1;"] + lines
            add(op,cid(op,src),[(bits | sm,sf | (7 << 9))],lines,cycles + EACYCLES[src],words(src,"w"),"{0} %Ew,%Dx".format(op.lower()),
                slow = op.startswith("DIV"))

# *******************************************************************************************
#
#                       Single operand : CLR NEG NEGX NOT TST TAS NBCD Scc
#
# *******************************************************************************************

def gensingle():
    for op,bits in (("NEGX",0x4000),("CLR",0x4200),("NEG",0x4400),("NOT",0x4600),("TST",0x4A00)):
        for size in "bwl":
            for dst in (ALL if op == "TST" else DATAALT):
                if dst == "An" and size == "b":
                    continue
                dm,df = eafield(dst)
                cycles = 2 + EACYCLES[dst] + (0 if dst == "Dn" or op == "TST" else 2)
                if op == "CLR":                                                 # (A 68020 doesn't read it first.)
                    lines = ([] if dst == "Dn" else address(dst,"ry",size)) + first(dst,size) + write(dst,"ry",size,"0") + ["LOGIC(0);"]
                    cycles = 2 + WRITECYCLES[dst]
                else:
                    lines = read(dst,"ry",size,"dst")
                    if op == "TST":
                        lines += ["LOGIC({0});".format(top(size,"dst"))]
                    elif op == "NOT":
                        lines += ["res = dst ^ {0};".format(MASK[size]),"LOGIC({0});".format(top(size,"res"))] + write(dst,"ry",size,"res")
                    elif op == "NEG":
                        lines += ["res = SUB({0},0);".format(top(size,"dst"))] + write(dst,"ry",size,back(size,"res"))
                    else:
                        lines += ["res = SUBX({0},0,{1});".format(top(size,"dst"),32 - BITS[size])] + write(dst,"ry",size,back(size,"res"))
                add(op+"."+size,cid(op,size,dst),[(bits | (sizebits(size) << 6) | dm,df)],lines,cycles,words(dst,size),"{0}.{1} %E{1}".format(op.lower(),size))
    for dst in DATAALT:
        dm,df = eafield(dst)
        add("TAS",cid("TAS",dst),[(0x4AC0 | dm,df)],read(dst,"ry","b","dst") + ["LOGIC(dst << 24);"] + write(dst,"ry","b","dst | 0x80"),
            (4 if dst == "Dn" else 12) + EACYCLES[dst],words(dst,"b"),"tas %Eb")
        add("NBCD",cid("NBCD",dst),[(0x4800 | dm,df)],read(dst,"ry","b","dst") + ["res = _SBCD(c,dst,0);"] + write(dst,"ry","b","res"),
            6 + EACYCLES[dst],words(dst,"b"),"nbcd %Eb")
    for cc in range(16):
        for dst in DATAALT:
            dm,df = eafield(dst)
            add("Scc",cid("S"+CCNAMES[cc],dst),[(0x50C0 | (cc << 8) | dm,df)],
                ([] if dst == "Dn" else address(dst,"ry","b")) + ["src = ({0}) ? 0xFF : 0;".format(CONDITIONS[cc])] + (["if (src != 0) TAKE(0,2);"] if dst == "Dn" else []) + first(dst,"b") + write(dst,"ry","b","src"),
                4 + WRITECYCLES[dst],words(dst,"b"),"s{0} %Eb".format(CCNAMES[cc].lower()))

# *******************************************************************************************
#
#                                   Shifts and rotates
#
# *******************************************************************************************

SHIFTS = [ ("ASR","ASL"),("LSR","LSL"),("ROXR","ROXL"),("ROR","ROL") ]
SHIFTCYCLES = { "ASR":6,"ASL":8,"LSR":4,"LSL":4,"ROXR":12,"ROXL":12,"ROR":8,"ROL":8 }

def genshifts():
    for kind,pair in enumerate(SHIFTS):
        for direction,op in enumerate(pair):
            for size in "bwl":
                base = 0xE000 | (direction << 8) | (sizebits(size) << 6) | (kind << 3)
                add(op+"."+size,cid(op,size,"imm"),[(base,0x0E07)],
                    ["cnt = ((rx - 1) & 7) + 1;","TAKE(0,2 * cnt);","res = _{0}(c,{1},cnt,{2},true);".format(op,dreg(size,"ry"),BITS[size])] + write("Dn","ry",size,"res"),
                    SHIFTCYCLES[op],0,"{0}.{1} %q9,%Dy".format(op.lower(),size))
                add(op+"."+size,cid(op,size,"reg"),[(base | 0x20,0x0E07)],
                    ["cnt = DREG(rx) & 63;","TAKE(0,2 * cnt);","res = _{0}(c,{1},cnt,{2},false);".format(op,dreg(size,"ry"),BITS[size])] + write("Dn","ry",size,"res"),
                    SHIFTCYCLES[op] + (2 if op in ("LSR","LSL") else 0),0,"{0}.{1} %Dx,%Dy".format(op.lower(),size))
            for dst in MEMALT:
                dm,df = eafield(dst)
                add(op+".w",cid(op,"mem",dst),[(0xE0C0 | (kind << 9) | (direction << 8) | dm,df)],
                    read(dst,"ry","w","dst") + ["res = _{0}(c,dst,1,16,true);".format(op)] + write(dst,"ry","w","res"),
                    6 + EACYCLES[dst],words(dst,"w"),"{0}.w %Ew".format(op.lower()))

# *******************************************************************************************
#
#                               Bit operations, and bit fields
#
# *******************************************************************************************

def genbits():
    for kind,(op,sym) in enumerate([ ("BTST",""),("BCHG","dst ^ src"),("BCLR","dst & ~src"),("BSET","dst | src") ]):
        for dynamic in (True,False):
            for dst in (DATA if op == "BTST" else DATAALT):
                if not dynamic and dst == "IMM":                                # (BTST #,# isn't one.)
                    continue
                dm,df = eafield(dst)
                match,free = (0x0100 | (kind << 6) | dm,df | (7 << 9)) if dynamic else (0x0800 | (kind << 6) | dm,df)
                size = "l" if dst == "Dn" else "b"
                lines = ["src = 1u << ({0} & {1});".format("DREG(rx)" if dynamic else "F16()",31 if dst == "Dn" else 7)]
                lines += read(dst,"ry",size,"dst") + ["c->fz = dst & src;"]
                if op != "BTST":
                    if dst == "Dn": lines += ["TAKE(0,(src >> 16) ? 2 : 0);"]
                    lines += write(dst,"ry",size,sym)
                add(op,cid(op,"dyn" if dynamic else "imm",dst),[(match,free)],lines,4 + EACYCLES[dst] + (0 if op == "BTST" or dst == "Dn" else 2),
                    words(dst,"b") + (0 if dynamic else 1),"{0} {1},%Eb".format(op.lower(),"%Dx" if dynamic else "%Ib"))
    disp = "ea = AREG(ry) + (uint32_t)(int32_t)(int16_t)F16();"
    add("MOVEP.w",cid("MOVEP","w","toreg"),[(0x0108,0x0E07)],[disp,"src = RD8(ea) << 8;src |= RD8(ea + 2);DREG16(rx) = src;"],11,1,"movep.w %Py,%Dx")
    add("MOVEP.l",cid("MOVEP","l","toreg"),[(0x0148,0x0E07)],
        [disp,"src = RD8(ea) << 24;src |= RD8(ea + 2) << 16;src |= RD8(ea + 4) << 8;src |= RD8(ea + 6);DREG(rx) = src;"],17,1,"movep.l %Py,%Dx")
    add("MOVEP.w",cid("MOVEP","w","tomem"),[(0x0188,0x0E07)],[disp,"src = DREG(rx);WR8(ea,src >> 8);WR8(ea + 2,src);"],11,1,"movep.w %Dx,%Py")
    add("MOVEP.l",cid("MOVEP","l","tomem"),[(0x01C8,0x0E07)],
        [disp,"src = DREG(rx);WR8(ea,src >> 24);WR8(ea + 2,src >> 16);WR8(ea + 4,src >> 8);WR8(ea + 6,src);"],17,1,"movep.l %Dx,%Py")
    #
    #       Bit fields. cnt is the width, 1 to 32, and the field is worked on at the top of a register.
    #
    WIDTH = "cnt = ((((ext & 0x20) ? DREG(ext & 7) : ext) - 1) & 31) + 1;"
    for kind,op in enumerate(["BFTST","BFEXTU","BFCHG","BFEXTS","BFCLR","BFFFO","BFSET","BFINS"]):
        for dst in ["Dn"] + (CTRLALT if op in ("BFCHG","BFCLR","BFSET","BFINS") else CONTROL):
            dm,df = eafield(dst)
            lines = ["ext = F16();"]
            if dst == "Dn":
                lines += ["const int32_t offset = (ext & 0x800) ? (int32_t)DREG((ext >> 6) & 7) : (int32_t)((ext >> 6) & 31);",WIDTH,
                          "const uint32_t o = offset & 31,mask = 0xFFFFFFFFu << (32 - cnt);",
                          "dst = DREG(ry);","src = ((o != 0) ? ((dst << o) | (dst >> (32 - o))) : dst) & mask;"]
            else:
                lines += address(dst,"ry","l") + \
                         ["const int32_t offset = (ext & 0x800) ? (int32_t)DREG((ext >> 6) & 7) : (int32_t)((ext >> 6) & 31);",WIDTH,
                          "const uint32_t o = offset & 7,mask = 0xFFFFFFFFu << (32 - cnt);","ea += offset >> 3;",
                          "dst = RD32(ea);","const uint32_t last = (o + cnt > 32) ? RD8(ea + 4) : 0;",
                          "src = ((dst << o) | ((o != 0) ? (last >> (8 - o)) : 0)) & mask;"]
            if op == "BFINS":
                lines += ["res = DREG((ext >> 12) & 7) << (32 - cnt);","(void)src;","LOGIC(res);"]
            else:
                lines += ["LOGIC(src);"]
                lines += { "BFTST":[],"BFCHG":["res = ~src & mask;"],"BFCLR":["res = 0;"],"BFSET":["res = mask;"],
                           "BFEXTU":["DREG((ext >> 12) & 7) = src >> (32 - cnt);"],
                           "BFEXTS":["DREG((ext >> 12) & 7) = (uint32_t)((int32_t)src >> (32 - cnt));"],
                           "BFFFO":["DREG((ext >> 12) & 7) = offset + ((src != 0) ? (uint32_t)__builtin_clz(src) : cnt);"] }[op]
            if op in ("BFCHG","BFCLR","BFSET","BFINS"):
                if dst == "Dn":
                    lines += ["DREG(ry) = (o != 0) ? ((dst & ~((mask >> o) | (mask << (32 - o)))) | (res >> o) | (res << (32 - o))) : ((dst & ~mask) | res);"]
                else:
                    lines += ["WR32(ea,(dst & ~(mask >> o)) | (res >> o));",
                              "if (o + cnt > 32) WR8(ea + 4,(last & ~((mask << (32 - o)) >> 24)) | ((res << (32 - o)) >> 24));"]
            regs = { "BFEXTU":",%rq","BFEXTS":",%rq","BFFFO":",%rq" }.get(op,"")
            add(op,cid(op,dst),[(0xE8C0 | (kind << 8) | dm,df)],lines,(8 if dst == "Dn" else 15) + (10 if op == "BFFFO" else 0) + EACYCLES[dst],1 + words(dst,"l"),
                "{0} %Km{1}%El%rf{2}".format(op.lower(),"%rq," if op == "BFINS" else "",regs))

# *******************************************************************************************
#
#                           Branches, jumps, subroutines, the stack
#
# *******************************************************************************************

def genbranches():
    for cc in range(16):
        add("DBcc",cid("DB"+CCNAMES[cc]),[(0x50C8 | (cc << 8),0x0007)],
            ["base = PCOF(pc);","src = (uint32_t)(int32_t)(int16_t)F16();",
             "if (!({0})) {{".format(CONDITIONS[cc]),
             "    res = (DREG16(ry) - 1) & 0xFFFF;DREG16(ry) = res;",
             "    if (LIKELY(res != 0xFFFF)) { BRANCH(base + src);NEXT(8,2,10); }","}","ENDLOOP((int32_t)src);"],
            8,1,"db{0} %Dy,%Jw".format("ra" if cc == 1 else CCNAMES[cc].lower()))
        for form,free,get,count in (("b",0x00FF,"src = (uint32_t)(int32_t)(int8_t)op;",0),
                                    ("w",0,"src = (uint32_t)(int32_t)(int16_t)F16();",1),("l",0,"src = F32();",2)):
            match = 0x6000 | (cc << 8) | (0xFF if form == "l" else 0)
            suffix = { "b":".s","w":"","l":".l" }[form]
            lines = ["base = PCOF(pc);",get]
            if cc == 1:
                add("BSR",cid("BSR",form),[(match,free)],lines + ["PUSH32(PCOF(pc));","JUMP(base + src);"],7,count,"bsr{0} %J{1}".format(suffix,form))
            elif cc == 0:
                add("Bcc",cid("BRA",form),[(match,free)],lines + ["BRANCH(base + src);"],6,count,"bra{0} %J{1}".format(suffix,form))
            else:
                add("Bcc",cid("B"+CCNAMES[cc],form),[(match,free)],
                    lines + ["if ({0}) {{ BRANCH(base + src);NEXT(6,{1},10); }}".format(CONDITIONS[cc],count + 1),"ENDLOOP((int32_t)src);"],
                    4,count,"b{0}{1} %J{2}".format(BCCNAMES[cc],suffix,form))
    for mode in CONTROL:
        m,f = eafield(mode)
        a = address(mode,"ry","l")
        n = words(mode,"l")
        add("JMP",cid("JMP",mode),[(0x4EC0 | m,f)],a + ["JUMP(ea);"],4 + ADDRESSCYCLES[mode],n,"jmp %El")
        add("JSR",cid("JSR",mode),[(0x4E80 | m,f)],a + ["PUSH32(PCOF(pc));","JUMP(ea);"],5 + ADDRESSCYCLES[mode],n,"jsr %El")
        add("LEA",cid("LEA",mode),[(0x41C0 | m,f | (7 << 9))],a + ["AREG(rx) = ea;"],2 + ADDRESSCYCLES[mode] // 2,n,"lea %El,%Ax")
        add("PEA",cid("PEA",mode),[(0x4840 | m,f)],a + ["PUSH32(ea);"],5 + ADDRESSCYCLES[mode] // 2,n,"pea %El")
    add("RTS","_RTS",[(0x4E75,0)],["ea = RD32(c->r[15]);c->r[15] += 4;","JUMP(ea);"],10,0,"rts")
    add("RTD","_RTD",[(0x4E74,0)],["src = (uint32_t)(int32_t)(int16_t)F16();","ea = RD32(c->r[15]);c->r[15] += 4 + src;","JUMP(ea);"],10,1,"rtd %Iw")
    add("RTR","_RTR",[(0x4E77,0)],["src = RD16(c->r[15]);ea = RD32(c->r[15] + 2);c->r[15] += 6;",
        "CPUSetSR((CPUGetSR() & 0xFF00) | (src & 0xFF));","JUMP(ea);"],14,0,"rtr",slow = True)
    add("RTE","_RTE",[(0x4E73,0)],["PRIVILEGED();","c->cyc = cyc;c->pc = pc;","cpuReturn();","cyc = c->cyc;pc = c->pc;"],20,0,"rte","LEAVE",True)
    link = ["ea = c->r[15] - 4;c->r[15] = ea;dst = AREG(ry);WR32(ea,dst);","AREG(ry) = ea;c->r[15] += src;"]
    add("LINK","_LINKW",[(0x4E50,0x0007)],["src = (uint32_t)(int32_t)(int16_t)F16();"] + link,5,1,"link %Ay,%Iw")
    add("LINK","_LINKL",[(0x4808,0x0007)],["src = F32();"] + link,6,2,"link.l %Ay,%Il")
    add("UNLINK","_UNLK",[(0x4E58,0x0007)],["ea = AREG(ry);src = RD32(ea);","c->r[15] = ea + 4;AREG(ry) = src;"],6,0,"unlk %Ay")

# *******************************************************************************************
#
#                                   MOVEM
#
# *******************************************************************************************

def genmovem():
    for size,szbit,n in (("w",0,2),("l",1,4)):
        for mode in ["AI","PD","DI","IX","AW","AL"]:
            m,f = eafield(mode)
            lines = ["src = F16();"]
            if mode == "PD":                                                    # (An itself : what it will be after one)
                lines += ["ea = AREG(ry);",
                          "for (const uint32_t *r = c->r + 15;src != 0;src >>= 1,r--) {",
                          "    if (src & 1) {{ ea -= {0};dst = *r;if (r == &AREG(ry)) dst -= PREDECREMENT({0});WR{1}(ea,dst);TAKE(2,{0} * 2); }}".format(n,BITS[size]),
                          "}","AREG(ry) = ea;"]
            else:
                lines += address(mode,"ry",size) + \
                         ["for (const uint32_t *r = c->r;src != 0;src >>= 1,r++) {",
                          "    if (src & 1) {{ WR{1}(ea,*r);ea += {0};TAKE(2,{0} * 2); }}".format(n,BITS[size]),"}"]
            add("MOVEM."+size,cid("MOVEM",size,"tomem",mode),[(0x4880 | (szbit << 6) | m,f)],lines,4 + WRITECYCLES[mode],1 + words(mode,size),
                "movem.{0} %Km%L{1},%E{0}".format(size,"r" if mode == "PD" else "n"))
        for mode in ["AI","PI","DI","IX","AW","AL","PCDI","PCIX"]:
            m,f = eafield(mode)
            lines = ["src = F16();"] + (["ea = AREG(ry);"] if mode == "PI" else address(mode,"ry",size))
            lines += ["for (uint32_t *r = c->r;src != 0;src >>= 1,r++) {",
                      "    if (src & 1) {{ dst = {0};*r = dst;ea += {1};TAKE(2,{1} * 2); }}".format(signextend(size,rd(size,"ea")),n),"}"]
            if mode == "PI":
                lines += ["AREG(ry) = ea;"]
            add("MOVEM."+size,cid("MOVEM",size,"toreg",mode),[(0x4C80 | (szbit << 6) | m,f)],lines,6 + EACYCLES[mode],1 + words(mode,size),
                "movem.{0} %Km%E{0},%Ln".format(size))

# *******************************************************************************************
#
#                                   Everything else
#
# *******************************************************************************************

def genmisc():
    add("SWAP","_SWAP",[(0x4840,0x0007)],["res = DREG(ry);res = (res >> 16) | (res << 16);DREG(ry) = res;","LOGIC(res);"],4,0,"swap %Dy")
    add("EXT.w","_EXTW",[(0x4880,0x0007)],["res = (uint32_t)(int32_t)(int8_t)DREG8(ry);","DREG16(ry) = res;","LOGIC(res);"],4,0,"ext.w %Dy")
    add("EXT.l","_EXTL",[(0x48C0,0x0007)],["res = (uint32_t)(int32_t)(int16_t)DREG16(ry);","DREG(ry) = res;","LOGIC(res);"],4,0,"ext.l %Dy")
    add("EXTB.l","_EXTBL",[(0x49C0,0x0007)],["res = (uint32_t)(int32_t)(int8_t)DREG8(ry);","DREG(ry) = res;","LOGIC(res);"],4,0,"extb.l %Dy")
    add("EXG","_EXG_DD",[(0xC140,0x0E07)],["src = DREG(rx);dst = DREG(ry);DREG(rx) = dst;DREG(ry) = src;"],2,0,"exg %Dx,%Dy")
    add("EXG","_EXG_AA",[(0xC148,0x0E07)],["src = AREG(rx);dst = AREG(ry);AREG(rx) = dst;AREG(ry) = src;"],2,0,"exg %Ax,%Ay")
    add("EXG","_EXG_DA",[(0xC188,0x0E07)],["src = DREG(rx);dst = AREG(ry);DREG(rx) = dst;AREG(ry) = src;"],2,0,"exg %Dx,%Ay")
    add("NOP","_NOP",[(0x4E71,0)],[],2,0,"nop")
    add("RESET","_RESET",[(0x4E70,0)],["PRIVILEGED();","c->cyc = cyc;c->pc = pc;","cpuResetDevices();","cyc = c->cyc;"],512,0,"reset","LEAVE",True)
    add("STOP","_STOP",[(0x4E72,0)],["PRIVILEGED();","src = F16();","CPUSetSR(src);","c->stopped = true;"],8,0,"stop %Iw","LEAVE",True)
    TRAPPED = "EXCEPTION({0},{1},PCOF(pc),{2});LEAVE();"
    add("TRAPV","_TRAPV",[(0x4E76,0)],["if (UNLIKELY(c->fv < 0)) {{ {0} }}".format(TRAPPED.format(7,2,"PCOF(pc) - 2"))],4,0,"trapv",slow = True)
    add("TRAP","_TRAP",[(0x4E40,0x000F)],["EXCEPTION(32 + (op & 15),0,PCOF(pc),0);"],0,0,"trap %Tv","LEAVE",True)
    add("BKPT","_BKPT",[(0x4848,0x0007)],["EXCEPTION(4,0,PCOF(pc - 1),0);","c->isTraced = false;"],0,0,"bkpt %q3","LEAVE",True)
    for cc in range(16):
        for form,skip,count in ((2,"pc += 1;",1),(3,"pc += 2;",2),(4,"",0)):
            add("TRAPcc",cid("TRAP"+CCNAMES[cc],count),[(0x50F8 | (cc << 8) | form,0)],
                ["ea = PCOF(pc - 1);"] + ([skip] if skip else []) + ["if ({0}) {{ {1} }}".format(CONDITIONS[cc],TRAPPED.format(7,2,"ea"))],
                4,count,"trap{0}{1}".format(CCNAMES[cc].lower(),{ 0:"",1:".w %Iw",2:".l %Il" }[count]),slow = True)
    add("MOVEtoUSP","_MOVEtoUSP",[(0x4E60,0x0007)],["PRIVILEGED();","c->usp = AREG(ry);"],2,0,"move %Ay,USP",slow = True)
    add("MOVEfromUSP","_MOVEfromUSP",[(0x4E68,0x0007)],["PRIVILEGED();","AREG(ry) = c->usp;"],2,0,"move USP,%Ay",slow = True)
    CC = "c->fx = (src >> 4) & 1;c->fn = src << 28;c->fz = ~src & 4;c->fv = src << 30;c->fc = src & 1;"
    for src in DATA:
        sm,sf = eafield(src)
        lines = read(src,"ry","w","src")
        add("MOVEtoCCR",cid("MOVEtoCCR",src),[(0x44C0 | sm,sf)],lines + [CC],4 + EACYCLES[src],words(src,"w"),"move %Ew,CCR")
        add("MOVEtoSR",cid("MOVEtoSR",src),[(0x46C0 | sm,sf)],["PRIVILEGED();"] + lines + ["CPUSetSR(src);"],8 + EACYCLES[src],words(src,"w"),
            "move %Ew,SR","LEAVE",True)
        for size,opmode,cast in (("w",0x180,"int16_t"),("l",0x100,"int32_t")):
            add("CHK",cid("CHK",size,src),[(0x4000 | opmode | sm,sf | (7 << 9))],
                ["const uint16_t *start = pc - 1;"] + read(src,"ry",size,"src") +
                ["dst = DREG(rx);","c->fz = {0};c->fv = 0;c->fc = 0;".format(dreg(size,"rx")),
                 "if (({0})dst < 0 || ({0})dst > ({0})src) {{ c->fn = (({0})dst < 0) ? -1 : 0;EXCEPTION(6,2,PCOF(pc),PCOF(start));LEAVE(); }}".format(cast)],
                8 + EACYCLES[src],words(src,size),"chk.{0} %E{0},%Dx".format(size),slow = True)
    for dst in DATAALT:
        dm,df = eafield(dst)
        where = [] if dst == "Dn" else address(dst,"ry","w")
        add("MOVEfromSR",cid("MOVEfromSR",dst),[(0x40C0 | dm,df)],["PRIVILEGED10();"] + where + ["src = CPUGetSR();"] + first(dst,"w") + write(dst,"ry","w","src"),
            8 + WRITECYCLES[dst],words(dst,"w"),"move SR,%Ew",slow = True)
        add("MOVEfromCCR",cid("MOVEfromCCR",dst),[(0x42C0 | dm,df)],where + ["src = CPUGetSR() & 0xFF;"] + write(dst,"ry","w","src"),
            4 + WRITECYCLES[dst],words(dst,"w"),"move CCR,%Ew",slow = True)
    #
    #       The 68020's long multiply and divide. An extension word has the registers, and if it is signed or 64 bits.
    #
    for src in DATA:
        sm,sf = eafield(src)
        add("MUL.l",cid("MULL",src),[(0x4C00 | sm,sf)],["ext = F16();"] + read(src,"ry","l","src") +
            ["const uint64_t p = (ext & 0x800) ? (uint64_t)((int64_t)(int32_t)src * (int32_t)DREG((ext >> 12) & 7)) : (uint64_t)src * DREG((ext >> 12) & 7);",
             "res = (uint32_t)p;dst = p >> 32;","c->fc = 0;c->fv = 0;",
             "if (ext & 0x400) { DREG(ext & 7) = dst;c->fn = dst;c->fz = dst | res; }",
             "else { c->fn = res;c->fz = res;if (dst != ((ext & 0x800) ? (uint32_t)((int32_t)res >> 31) : 0)) c->fv = -1; }",
             "DREG((ext >> 12) & 7) = res;"],43 + EACYCLES[src],1 + words(src,"l"),"mul.l %Km%El,%rh:%rq",slow = True)
        add("DIV.l",cid("DIVL",src),[(0x4C40 | sm,sf)],["const uint16_t *start = pc - 1;","ext = F16();"] + read(src,"ry","l","src") +
            ["if (src == 0) { EXCEPTION(5,2,PCOF(pc),PCOF(start));LEAVE(); }","cpuDivideLong(ext,src);"],
            78 + EACYCLES[src],1 + words(src,"l"),"div.l %Km%El,%rh:%rq",slow = True)
    #
    #       CAS, CAS2, CHK2 and CMP2.
    #
    for size,bits in (("b",0x0AC0),("w",0x0CC0),("l",0x0EC0)):
        for dst in MEMALT:
            dm,df = eafield(dst)
            add("CAS."+size,cid("CAS",size,dst),[(bits | dm,df)],["ext = F16();"] + read(dst,"ry",size,"dst") +
                ["src = {0};".format(dreg(size,"ext & 7"))] + compare(size) +
                ["if (c->fz == 0) {{ {0} }} else {{ {1} = dst; }}".format(wr(size,"ea",dreg(size,"(ext >> 6) & 7")),dreg(size,"ext & 7"))],
                15 + EACYCLES[dst],1 + words(dst,size),"cas.{0} %Km%rh,%ru,%E{0}".format(size),slow = True)
        if size != "b":
            add("CAS2."+size,cid("CAS2",size),[(bits | 0x3C,0)],
                ["const uint32_t e1 = F16(),e2 = F16(),a1 = c->r[e1 >> 12],a2 = c->r[e2 >> 12];",
                 "const uint32_t d1 = {0};const uint32_t d2 = {1};".format(rd(size,"a1"),rd(size,"a2")),
                 "src = {0};dst = d1;".format(dreg(size,"e1 & 7"))] + compare(size) +
                ["if (c->fz == 0) {{ src = {0};dst = d2;{1} }}".format(dreg(size,"e2 & 7"),compare(size)[0]),
                 "if (c->fz == 0) {{ {0}{1} }}".format(wr(size,"a1",dreg(size,"(e1 >> 6) & 7")),wr(size,"a2",dreg(size,"(e2 >> 6) & 7"))),
                 "else {{ {0} = d2;{1} = d1; }}".format(dreg(size,"e2 & 7"),dreg(size,"e1 & 7"))],24,2,"cas2.{0} %Iw,%Iw".format(size),slow = True)
    for size,bits,n in (("b",0x00C0,1),("w",0x02C0,2),("l",0x04C0,4)):
        for src in CONTROL:
            sm,sf = eafield(src)
            add("CHK2."+size,cid("CHK2",size,src),[(bits | sm,sf)],
                ["const uint16_t *start = pc - 1;","ext = F16();"] + address(src,"ry",size) +
                ["const uint32_t low = {0};const uint32_t high = {1};".format(signextend(size,rd(size,"ea")),signextend(size,rd(size,"ea + " + str(n)))),
                 "src = c->r[ext >> 12];if (!(ext & 0x8000)) src = {0};".format(signextend(size,"src")),
                 "c->fz = (src != low && src != high);",
                 "c->fc = (low <= high) ? (src < low || src > high) : (src > high && src < low);",
                 "if (c->fc && (ext & 0x800)) { EXCEPTION(6,2,PCOF(pc),PCOF(start));LEAVE(); }"],
                18 + EACYCLES[src],1 + words(src,size),"chk2.{0} %Km%E{0},%rR".format(size),slow = True)
    #
    #       MOVEC, MOVES, PACK and UNPK.
    #
    add("MOVEC","_MOVECfrom",[(0x4E7A,0)],["PRIVILEGED();","ext = F16();",
        "if (!cpuGetControl(ext & 0xFFF,&c->r[ext >> 12])) { EXCEPTION(4,0,PCOF(pc) - 4,0);c->isTraced = false;LEAVE(); }"],6,1,"movec %Km%rc,%rR",slow = True)
    add("MOVEC","_MOVECto",[(0x4E7B,0)],["PRIVILEGED();","ext = F16();",
        "if (!cpuSetControl(ext & 0xFFF,c->r[ext >> 12])) { EXCEPTION(4,0,PCOF(pc) - 4,0);c->isTraced = false;LEAVE(); }"],12,1,"movec %Km%rR,%rc","LEAVE",True)
    for size,bits in (("b",0x0E00),("w",0x0E40),("l",0x0E80)):
        for dst in MEMALT:
            dm,df = eafield(dst)
            add("MOVES."+size,cid("MOVES",size,dst),[(bits | dm,df)],["PRIVILEGED();","ext = F16();"] + address(dst,"ry",size) +
                ["if (ext & 0x800) {{ src = c->r[ext >> 12];{0} }}".format(wr(size,"ea","src")),
                 "else {{ src = {0};if (ext & 0x8000) c->r[ext >> 12] = {1}; else {2} = src; }}".format(rd(size,"ea"),signextend(size,"src"),dreg(size,"ext >> 12"))],
                7 + EACYCLES[dst],1 + words(dst,size),"moves.{0} %Km%rR,%E{0}".format(size),slow = True)
    add("PACK","_PACK_D",[(0x8140,0x0E07)],["src = DREG16(ry) + F16();","DREG8(rx) = ((src >> 4) & 0xF0) | (src & 0x0F);"],6,1,"pack %Dy,%Dx,%Iw")
    add("PACK","_PACK_M",[(0x8148,0x0E07)],["ea = AREG(ry) - 2;AREG(ry) = ea;src = RD16(ea) + F16();",
        "ea = AREG(rx) - BSTEP(rx);AREG(rx) = ea;WR8(ea,((src >> 4) & 0xF0) | (src & 0x0F));"],13,1,"pack %-y,%-x,%Iw")
    add("UNPK","_UNPK_D",[(0x8180,0x0E07)],["src = DREG8(ry);","DREG16(rx) = (((src << 4) & 0xF00) | (src & 0x0F)) + F16();"],8,1,"unpk %Dy,%Dx,%Iw")
    add("UNPK","_UNPK_M",[(0x8188,0x0E07)],["ea = AREG(ry) - BSTEP(ry);AREG(ry) = ea;src = RD8(ea);src = (((src << 4) & 0xF00) | (src & 0x0F)) + F16();",
        "ea = AREG(rx) - 2;AREG(rx) = ea;WR16(ea,src);"],13,1,"unpk %-y,%-x,%Iw")

# *******************************************************************************************
#
#       The busiest handlers, which are in the board's internal RAM : what compilers and games use most.
#
# *******************************************************************************************

def busiest():
    names = ["_RTS","_BSR_b","_BSR_w","_BRA_b","_BRA_w","_MOVEQ","_SWAP","_EXT_w","_EXT_l"]
    for n in [h[0] for h in handlers]:
        if n[1:4] in ("BNE","BEQ","BCC","BCS","BGE","BLT","BGT","BLE","BHI","BLS","BPL","BMI","Bcc") or n[1:3] == "DB": names.append(n)
        if any(n.startswith(p) for p in ("_MOVE_w_","_MOVE_l_","_MOVE_b_")) and all(m in ("Dn","An","AI","PI","PD","DI") for m in n.split("_")[3:]): names.append(n)
        if any(n.startswith(p) for p in ("_ADD_w_","_ADD_l_","_SUB_w_","_SUB_l_","_CMP_w_","_CMP_l_","_AND_w_")) and all(m in ("Dn","An","PI","DI","AI") for m in n.split("_")[3:]): names.append(n)
        if n in ("_ADDQ_l_An","_ADDQ_l_Dn","_ADDQ_w_Dn","_SUBQ_l_Dn","_SUBQ_w_Dn","_SUBQ_l_An","_LEA_DI","_TST_w_Dn","_TST_l_Dn","_TST_b_Dn","_LSR_w_imm","_LSL_w_imm"): names.append(n)
    return set(names)

# *******************************************************************************************
#
#                                   Writing the files
#
# *******************************************************************************************

HEADER = """// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      {0}
//      Purpose :   {1}
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Generated by scripts/generate.py : don't change it, change that.
//
// *******************************************************************************************
// *******************************************************************************************

"""

def table(c,kind,name,values):
    c.write("{0} {1}[{2}] = {{\n    0,\n".format(kind,name,len(values) + 1))
    for v,comment in values:
        c.write("    {0},{1}// {2}\n".format(v," " * (6 - len(str(v))),comment))
    c.write("};\n\n")

def writefiles(includeDir,srcDir):
    with open(os.path.join(includeDir,"cpu_handlers.h"),"w") as h:
        h.write(HEADER.format("cpu_handlers.h","The 68020's instruction handlers (for cpu_core.c)."))
        h.write("#pragma once\n\n")
        for cname,name,body,dis,slow in handlers:
            h.write("static {0}void {1}(uint32_t op,CPUSTATE *c,const uint16_t *pc,int32_t cyc) {{\n".format("RARE " if slow else ("HOTTEST(" if cname in HOTTEST else "HOT(") + cname + ") ",cname))
            for line in body:
                h.write("    " + line + "\n")
            h.write("}\n\n")
        h.write("#ifndef CPU_TABLE\n#define CPU_TABLE static\n#endif\nCPU_TABLE const CPUHANDLER cpuHandlers[{0}] = {{\n    _ILLEGAL,\n".format(len(handlers) + 1))
        for cname,name,body,dis,slow in handlers:
            h.write("    {0},\n".format(cname))
        h.write("};\n")
    with open(os.path.join(srcDir,"cpu_patterns.c"),"w") as c:
        c.write(HEADER.format("cpu_patterns.c","The 68020's opcodes : which handler each is, its name, its disassembly."))
        c.write('#include "cpu_module.h"\n#include "cpu_module_local.h"\n\n')
        c.write("const char *const cpuNames[] = {\n" + "".join('    "{0}",\n'.format(n) for n in names) + "};\n\n")
        table(c,"const uint16_t","cpuHandlerNames",[(names.index(name),cname) for cname,name,body,dis,slow in handlers])
        formats = []
        for cname,name,body,dis,slow in handlers:
            if dis not in formats:
                formats.append(dis)
        c.write("const char *const cpuFormats[] = {\n" + "".join('    "{0}",\n'.format(f) for f in formats) + "};\n\n")
        table(c,"const uint16_t","cpuHandlerFormats",[(formats.index(dis),cname) for cname,name,body,dis,slow in handlers])
        c.write("const CPUPATTERN cpuPatterns[] = {\n")
        for match,free,handler,name,isOld in patterns:
            c.write("    {{ 0x{0:04X},0x{1:04X},{2},{3},{4} }},\n".format(match,free,handler,names.index(name),int(isOld)))
        c.write("}};\n\nconst int cpuPatternCount = {0};\n".format(len(patterns)))

genmove()
genarithmetic()
gensingle()
genshifts()
genbits()
genbranches()
genmovem()
genmisc()
HOTTEST = set()                                                                 # busiest() : only 5% faster, for 36K
writefiles(sys.argv[1],sys.argv[2])
print("{0} handlers, {1} patterns".format(len(handlers),len(patterns)))
