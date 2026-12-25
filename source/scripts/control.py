#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the Amiga emulator (on the board, or the PC) from the PC.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It talks to the control part (components/control) over the board's USB-C port, or the
#       runtime's TCP port (make run ARGS=-control). The board's log is off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted. The machine
#       can be reset, stopped and run for a number of frames, its registers, memory and video
#       RAM read and changed, programs loaded, and the display saved.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,socket,struct,subprocess,sys,time,zlib

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                               The link to the board or runtime
#
# *******************************************************************************************

class Link:
    def __init__(self,port,verbose = False):
        self.verbose = verbose
        self.buffer = b""
        if port.startswith("tcp:"):
            host,number = port[4:].rsplit(":",1)
            try:
                self.socket = socket.create_connection((host,int(number)),timeout = 5)
            except OSError as e:
                raise ControlError("Can't connect to {0} : is the runtime running with -control ? ({1})".format(port,e))
            self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            self.serial = None
        else:
            try:
                import serial
            except ImportError:
                raise ControlError("pyserial is needed for the board : pip install pyserial")
            try:
                self.serial = serial.Serial(port,115200,timeout = 0.1)
            except serial.SerialException as e:
                raise ControlError("Can't open {0} ({1})".format(port,e))
            self.socket = None
        self._Start()

    def _Send(self,data):
        if self.socket is not None:
            self.socket.sendall(data)
        else:
            self.serial.write(data)

    def _Receive(self):
        if self.socket is not None:
            self.socket.settimeout(0.1)
            try:
                data = self.socket.recv(65536)
                if data == b"":
                    raise ControlError("The connection was closed")
                return data
            except socket.timeout:
                return b""
        return self.serial.read(max(1,self.serial.in_waiting))

    def _ReadLine(self,timeout):
        end = time.time() + timeout
        while b"\n" not in self.buffer:
            if time.time() > end:
                raise ControlError("No reply")
            self.buffer += self._Receive()
        line,self.buffer = self.buffer.split(b"\n",1)
        return line.decode("latin-1").strip()

    #
    #       Start : HELLO, until it is answered, skipping any log text before it.
    #
    def _Start(self):
        for attempt in range(5):
            self._Send(b"\nHELLO\n")
            end = time.time() + 2
            while time.time() < end:
                try:
                    line = self._ReadLine(end - time.time())
                except ControlError:
                    break
                if line.startswith("OK AMIGACONTROL"):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    self.lastReply = time.time()
                    return
        raise ControlError("The Amiga does not answer : is the emulator running ?")

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if time.time() - self.lastReply > 8:                                    # Gone quiet for 10s, the board ends the link.
            self.buffer = b""
            self._Start()
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        self.lastReply = time.time()
        if self.verbose:
            print("<",reply[:100],file = sys.stderr)
        if reply.startswith("ERR"):
            raise ControlError("{0} : {1}".format(words[0],reply[4:]))
        if not reply.startswith("OK"):
            raise ControlError("{0} : strange reply {1}".format(words[0],reply[:40]))
        return reply[3:]

    def Close(self):
        try:
            self.Command("BYE",timeout = 2)
        except Exception:
            pass
        if self.socket is not None:
            self.socket.close()
        else:
            self.serial.close()

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):
    return Hex(name.encode("utf-8"))

# *******************************************************************************************
#
#                                   Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        reply = self.link.Command("DIR",Name(directory) or "2F")
        entries = []
        for item in reply.split(",") if reply != "" else []:
            kind,size,name = item.split(":",2)
            name = bytes.fromhex(name).decode("utf-8")
            if name not in (".",".."):
                entries.append((name,kind == "D",int(size,16)))
        return sorted(entries,key = lambda e: (not e[1],e[0].lower()))

    def Read(self,name,offset,count):
        return bytes.fromhex(self.link.Command("READ",Name(name),"{0:X}".format(offset),"{0:X}".format(count)))

    def ReadAll(self,name,progress = None):
        data = b""
        while True:
            part = self.Read(name,len(data),CHUNK)
            data += part
            if progress:
                progress(len(data))
            if len(part) < CHUNK:
                return data

    def Write(self,name,offset,data):
        self.link.Command("WRITE",Name(name),"{0:X}".format(offset),Hex(data))

    def WriteAll(self,name,data,progress = None):
        self.link.Command("CREATE",Name(name))
        for offset in range(0,len(data),CHUNK):
            self.Write(name,offset,data[offset:offset+CHUNK])
            if progress:
                progress(offset + len(data[offset:offset+CHUNK]))

    def WriteImage(self,name,local):
        """A big file that is mostly empty : its zeros aren't sent, and the empty end is only made."""
        size,runs = os.path.getsize(local),[]                                   # (is it zeros, offset, count)
        with open(local,"rb") as h:
            for offset in range(0,size,CHUNK):
                part = h.read(CHUNK)
                zero = part.count(0) == len(part)
                if zero and runs and runs[-1][0]: runs[-1][2] += len(part)
                else: runs.append([ zero,offset,len(part) ])
        total = sum(r[2] for r in runs if not r[0])
        self.link.Command("CREATE",Name(name))
        self.link.Command("WRITE",Name(name),"{0:X}".format(size - 1),"00",timeout = 300)
        progress,sent = Progress(name,total),0
        with open(local,"rb") as h:
            for n,(zero,offset,count) in enumerate(runs):
                if not zero:
                    h.seek(offset)
                    self.Write(name,offset,h.read(count))
                    sent += count
                    if progress: progress(sent)
                elif n < len(runs) - 1:
                    for at in range(offset,offset + count,65536):
                        self.link.Command("ZERO",Name(name),"{0:X}".format(at),"{0:X}".format(min(65536,offset + count - at)))
        print("{0} : {1} bytes, {2} sent".format(name,size,sent))

    def Delete(self,name):
        self.link.Command("DELETE",Name(name))

    def Rename(self,old,new):
        self.link.Command("RENAME",Name(old),Name(new))

    def MakeDirectory(self,name):
        self.link.Command("MKDIR",Name(name))

    def Exists(self,name):
        directory,_,leaf = name.rstrip("/").rpartition("/")
        return any(e[0] == leaf for e in self.List(directory or "/"))

# *******************************************************************************************
#
#                                       The machine
#
# *******************************************************************************************

FRAME_RATE = 3546895 / (227 * 313)                                                # 49.92 frames a second

REGISTERS = ["D{0}".format(i) for i in range(8)] + ["A{0}".format(i) for i in range(8)] + ["PC","SR"]
CHIPS = ["LINE","DMACON","INTENA","INTREQ","BPLCON0","FMODE","DIWSTRT","DIWSTOP","DDFSTRT","DDFSTOP","COP1LC","COP2LC","COPPC"] + ["BPL{0}PT".format(i + 1) for i in range(8)]
CUSTOM = { "dmaconr":0x02,"vposr":0x04,"vhposr":0x06,"joy0dat":0x0A,"joy1dat":0x0C,"adkconr":0x10,"potgor":0x16,"intenar":0x1C,"intreqr":0x1E,
           "dmacon":0x96,"intena":0x9A,"intreq":0x9C,"adkcon":0x9E,"bplcon0":0x100,"bplcon1":0x102,"bplcon2":0x104,"bplcon3":0x106,"bplcon4":0x10C,
           "fmode":0x1FC,"diwstrt":0x8E,"diwstop":0x90,"diwhigh":0x1E4,"ddfstrt":0x92,"ddfstop":0x94,"color00":0x180 }

#
#       Keys, by name, as their USB codes. SHIFT, CTRL, ALT and WIN are bits of a byte.
#
KEYS = { "return":0x28,"enter":0x28,"esc":0x29,"backspace":0x2A,"tab":0x2B,"space":0x2C,"-":0x2D,"=":0x2E,
         "[":0x2F,"]":0x30,"\\":0x31,";":0x33,"'":0x34,"`":0x35,",":0x36,".":0x37,"/":0x38,"caps":0x39,
         "print":0x46,"scroll":0x47,"pause":0x48,"insert":0x49,"home":0x4A,"pageup":0x4B,"delete":0x4C,
         "end":0x4D,"pagedown":0x4E,"right":0x4F,"left":0x50,"down":0x51,"up":0x52,"0":0x27 }
KEYS.update({ "kp{0}".format(i):0x59 + (i + 9) % 10 for i in range(10) })
KEYS.update({ "win":0xE3 })
KEYS.update({ chr(97 + i):4 + i for i in range(26) })
KEYS.update({ chr(49 + i):0x1E + i for i in range(9) })
KEYS.update({ "f{0}".format(i + 1):0x3A + i for i in range(12) })
MODIFIERS = { "ctrl":0x01,"shift":0x02,"alt":0x04,"win":0x08,"rctrl":0x10,"rshift":0x20,"altgr":0x40 }

JOYSTICK = { "up":1,"down":2,"left":4,"right":8,"fire":16,"second":32,"yellow":0x80,"green":0x100,"forward":0x200,"back":0x400,"play":0x800 }

def PressKeys(link,text,seconds):                                               # Joined with +
    modifiers,codes = 0,[]
    for name in text.lower().split("+") if text != "+" else [ "shift","=" ]:
        if name in MODIFIERS:
            modifiers |= MODIFIERS[name]
        elif name in KEYS:
            codes.append(KEYS[name])
        else:
            raise ControlError("No key {0} : {1}".format(name," ".join(list(MODIFIERS) + list(KEYS))))
    link.Command("KEYS","{0:X}".format(modifiers),*([Hex(bytes(codes))] if codes else []))
    time.sleep(seconds)
    link.Command("KEYS","0")

#
#       The copper's list, as it is in memory. (To where it waits for ever, or a number of lines.)
#
def Copper(link,address,count):
    data = ReadMemory(link,address,count * 4)
    names = { v:k.upper() for k,v in CUSTOM.items() }
    for i in range(count):
        a,b = struct.unpack(">HH",data[i * 4:i * 4 + 4])
        if not a & 1: text = "MOVE #${0:04X},{1}".format(b,names.get(a & 0x1FE,"${0:03X}".format(a & 0x1FE)))
        else: text = "{0} line {1}, across ${2:02X}, mask {3:04X}".format("SKIP" if b & 1 else "WAIT",a >> 8,a & 0xFE,b)
        print("{0:06X} {1:04X} {2:04X}  {3}".format(address + i * 4,a,b,text))
        if a == 0xFFFF and b == 0xFFFE: break

def TypeText(link,text):
    text = text.replace("\\n","\n")
    for at in range(0,len(text),200):
        part = text[at:at + 200]
        link.Command("TYPE",Hex(part.encode("latin-1")))
        time.sleep(len(part) * 9 / FRAME_RATE + 0.2)

def WaitFrames(link,timeout):                                                   # Until RUN's frames are done
    end = time.time() + timeout
    while int(link.Command("STATUS").split()[1],16) != 0:
        if time.time() > end:
            raise ControlError("The frames took too long")
        time.sleep(0.02)

#
#       Memory, as the CPU sees it (PEEK), a bank (BANK <n>).
#
def ReadMemory(link,address,count,command = "PEEK"):
    data = b""
    while len(data) < count:
        n = min(CHUNK,count - len(data))
        data += bytes.fromhex(link.Command(command,"{0:X}".format(address + len(data)),"{0:X}".format(n)))
    return data

def WriteMemory(link,address,data,command = "POKE"):
    for offset in range(0,len(data),CHUNK):
        link.Command(command,"{0:X}".format(address + offset),Hex(data[offset:offset+CHUNK]))

def Dump(address,data):
    for i in range(0,len(data),16):
        row = data[i:i+16]
        text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
        print("{0:05X}  {1:<48} {2}".format(address + i," ".join("{0:02X}".format(b) for b in row),text))

#
#       The display, as rows of red, green and blue bytes, and saved as a PNG.
#
def Picture(link):
    running = link.Command("STATUS").split()[0] == "0"
    if running: link.Command("PAUSE")                                           # (It takes a second or two to read.)
    try:
        return Rows(link)
    finally:
        if running: link.Command("RESUME")

def Rows(link):
    rows = []
    for y in range(720):
        reply = link.Command("LINE","{0:X}".format(y))
        if reply == "=":
            rows.append(rows[-1])
        else:
            rows.append(b"".join(bytes.fromhex(reply[i+3:i+9]) * int(reply[i:i+3],16) for i in range(0,len(reply),9)))
    return rows

def SavePNG(name,rows):
    def Chunk(kind,data):
        return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind + data))
    with open(name,"wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + Chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0]) // 3,len(rows),8,2,0,0,0)))
        f.write(Chunk(b"IDAT",zlib.compress(b"".join(b"\0" + r for r in rows))) + Chunk(b"IEND",b""))

# *******************************************************************************************
#
#                               How fast it goes, and what takes the time
#
# *******************************************************************************************

def Stats(link):                                                                # us, cycles, us busy, frames, drawn, memory
    return [int(v,16) for v in link.Command("STATS").split()]

def Tasks(link):                                                                # name : (core, us since the last time)
    reply = link.Command("TASKS")
    tasks = {}
    for item in reply.split(",") if reply != "" else []:
        name,core,us = item.split(":")
        tasks[name] = (int(core),int(us,16))
    return tasks

def Measure(link,seconds,speed,cores):
    old = int(link.Command("SPEED"),16)
    paused = link.Command("STATUS").split()[0] == "1"
    link.Command("RESUME")
    link.Command("SPEED","{0:X}".format(speed))
    try:
        time.sleep(1)                                                           # (Settle.)
        a = Stats(link);Tasks(link)
        time.sleep(seconds)
        b = Stats(link);tasks = Tasks(link)
    finally:
        link.Command("SPEED","{0:X}".format(old))
        if paused:
            link.Command("PAUSE")
    us,cycles,busy,frames,drawn = [b[i] - a[i] for i in range(5)]
    rate = 59.94 if link.Command("BUILD").split()[0] != "0" else FRAME_RATE
    print("{0} for {1:.1f} seconds".format("Flat out" if speed == 0 else "{0} times real speed".format(speed),us / 1e6))
    print("  Frames          : {0:.1f} a second ({1:.2f} times real speed), {2:.1f} of them drawn".format(
        frames * 1e6 / us,frames * 1e6 / us / rate,drawn * 1e6 / us))
    print("  The CPU         : {0:.2f}MHz".format(cycles / us))
    print("  The machine     : {0:.1f}% of core 0, and of the rest, control, USB and waiting".format(busy * 100 / us))
    print("  Memory free     : {0}K on the chip".format(b[5] // 1024))
    if cores:
        if not tasks:
            print("(The PC has no tasks.)")
        for core in (0,1,-1):
            names = sorted((n for n in tasks if tasks[n][0] == core and tasks[n][1] * 1000 > us),key = lambda n: -tasks[n][1])
            if core == 0 and tasks:
                print("  Core 0          : main has all but what is shown")
            for n in names:
                if n != "main":
                    print("  {0:<15} : {1:<14} {2:5.1f}%".format("Core {0}".format(core) if core >= 0 else "Either core",
                          "idle" if n.startswith("IDLE") else n,tasks[n][1] * 100 / us))

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

#
#       Where one of the board's cores spends its time : a timer keeps the address being run, 4000 times a
#       second, and the compiler's addr2line says what each is.
#
def Profile(link,core1,lines):
    link.Command("PROFILE","FB","1" if core1 else "0")
    time.sleep(2.1)
    where = []
    while len(where) < 8192:
        some = link.Command("PROFILE","0","{0:X}".format(len(where))).split()
        if not some: break
        where += some
    here = os.path.dirname(os.path.abspath(__file__))
    elf = os.path.join(here,"..","amiga","build","board","p4","firmware.elf")
    tool = os.path.expanduser("~/.platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf-addr2line")
    different = sorted(set(where))
    out = subprocess.run([ tool,"-f","-e",elf ] + different,capture_output = True,text = True).stdout.split("\n")
    names = {}
    for i,a in enumerate(different):
        place = os.path.basename(out[i * 2 + 1].split(" ")[0])
        names[a] = place + "  " + out[i * 2] if lines else out[i * 2]
    counts = {}
    for a in where: counts[names[a]] = counts.get(names[a],0) + 1
    for name,count in sorted(counts.items(),key = lambda c:-c[1])[:40]:
        print("{0:5.1f}%  {1}".format(count * 100 / len(where),name))

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

def Number(text):
    try:
        return ReadNumber(text.strip().lower())
    except ValueError:
        raise ControlError("Not a number : {0}".format(text)) from None

def ReadNumber(text):
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

def Main():
    parser = argparse.ArgumentParser(description = "Control the Amiga emulator, on the board or on the PC.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> ... [file|dir/]   copy a file to the storage, or several into a directory
  rm [-r] <file> ...            delete files, or empty directories. -r : and all that is in them
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory
  roms [local dir]              put the ROMs in /roms/amiga (from build/roms/amiga)

  reset [cold]                  reset, or as if it had been switched off
  sound                         what was played in the last 10ms
  machine [n]                   which it is, 1200, 500 (an A500) or 32 (a CD32), each from its own ROM
  build [pal|ntsc] [fast] [chip] [0|1]   the television, megabytes of fast RAM, K of an A500's chip RAM,
                                and the directory drive, from reset cold
  turbo [n]                     the CPU's speed, 1 to 8 times
  cd [name]                     the CD in a CD32 : a CUE or ISO, or - for none
  drive [drive] [name]          the same for the hard drives, 0 and 1 : an HDF. Then reset cold
  disk [drive] [name]           what is in the drives, or change it : an ADF, or - for none
  pause / resume                stop and start it
  run <frames>                  run that many frames, then pause
  profile [core] [lines]        where the board's time goes, by function or line, over 2 seconds
  speed [n]                     show or set the speed : 1-16 times, 0 flat out
  status                        paused or not, and the frame count
  network                       its state, and its address

  regs [reg=value ...]          show the 68020's registers, or change them
  chips                         where the beam is, DMA, interrupts, the display's registers and pointers
  peek <address> [count]        show memory, but not chips
  poke <address> <byte> ...     change memory, or a chip
  io <register> [value]         read a custom register (which can change it), or write it : 3 digits, or its name
  dis [address] [count]         disassemble (default : from the PC)
  copper [address] [count]      a copper list (default : the first)
  mouse <across> <down> [n]     move it (decimal) ; buttons are 1 left, 2 right, 4 middle
  joy <1 | 2> <moves> ...       move a joystick : up down left right fire second, one after another. Those
                                joined with + go together (left+fire)
  type <text>                   type it ; \\n is RETURN
  key <keys> ...                press keys, one after another. Those joined with + go
                                together (ctrl+shift+a) ; scroll is the debugger's

  shot [local]                  save the display, as a PNG file (default shot.png)
  bench [seconds]               run flat out for a time (default 10) : its speed
  cores [seconds] [speed]       what each core is doing (default : 10 seconds, real speed)

numbers are hex ($ or 0x may go before them, # for decimal).""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the PC version, at " + RUNTIME_PORT)
    parser.add_argument("-t","--timeout",type = float,default = 60,help = "seconds to wait for run")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.print_help()
        return 0
    link = Link(args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT),args.verbose)
    try:
        Run(link,args.command,args)
    finally:
        link.Close()
    return 0

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Run(link,words,args):
    command,words = words[0].lower(),words[1:]
    storage = Storage(link)
    if command == "ls":
        Need(words,0,1,"ls [dir]")
        for name,isDirectory,size in storage.List(words[0] if words else "/"):
            print("{0:>10}  {1}".format("<dir>" if isDirectory else size,name))
    elif command == "get":
        Need(words,1,2,"get <file> [local]")
        data = storage.ReadAll(words[0])
        local = words[1] if len(words) > 1 else os.path.basename(words[0])
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,999,"put <local> ... [file|dir/]")
        target = words.pop() if len(words) > 1 else ""
        if len(words) > 1 and not target.endswith("/"):
            raise ControlError("Several files go into a directory : end its name with /")
        for local in words:
            name = target + os.path.basename(local) if target == "" or target.endswith("/") else target
            data = open(local,"rb").read()
            storage.WriteAll(name,data,Progress(name,len(data)))
            print("{0} : {1} bytes".format(name,len(data)))
    elif command == "rm":
        Need(words,1,999,"rm [-r] <file> ...")
        def Remove(name):                                                           # All that is in it first
            entries = storage.List(name.rsplit("/",1)[0] or "/")
            if (name.rsplit("/",1)[-1],True) in [ (n,d) for n,d,_ in entries ]:
                for n,_,_ in storage.List(name): Remove(name + "/" + n)
            storage.Delete(name)
        everything = words[0] == "-r"
        for name in words[1:] if everything else words:
            if everything: Remove(name.rstrip("/"))
            else: storage.Delete(name)
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(words[0],words[1])
    elif command == "roms":
        Need(words,0,1,"roms [local dir]")
        source = words[0] if words else os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/amiga")
        if not os.path.isdir(source) or not os.listdir(source): raise ControlError("There are none in {0} : see documents/roms.md".format(source))
        for name in ("/roms","/roms/amiga"):
            if (name.split("/")[-1],True) not in [ (n,d) for n,d,_ in storage.List(name.rsplit("/",1)[0] or "/") ]: storage.MakeDirectory(name)
        for name in sorted(n for n in os.listdir(source) if n.endswith(".rom")):
            data = open(os.path.join(source,name),"rb").read()
            storage.WriteAll("/roms/amiga/" + name,data,Progress(name,len(data)))
            print("/roms/amiga/{0} : {1} bytes".format(name,len(data)))
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakeDirectory(words[0])
    elif command == "reset":
        Need(words,0,1,"reset [cold]")
        link.Command("RESET","1" if words else "0")
    elif command == "sound":
        Need(words,0,0,"sound")
        data = bytes.fromhex(link.Command("SOUND"))
        left = struct.unpack("<{0}h".format(len(data) // 2),data)[::2]
        middle = (max(left) + min(left)) / 2
        ups = [i for i in range(1,len(left)) if left[i - 1] < middle <= left[i]]
        print("{0} from top to bottom (of 65535)".format(max(left) - min(left)) +
              (", about {0:.0f}Hz".format(48000 * (len(ups) - 1) / (ups[-1] - ups[0])) if len(ups) > 1 else ""))
    elif command == "joy":
        Need(words,2,99,"joy <1 | 2> <moves> ...")
        for move in words[1:]:
            bits = 0
            for name in move.lower().split("+"):
                if name not in JOYSTICK:
                    raise ControlError("No move {0} : {1}".format(name," ".join(JOYSTICK)))
                bits |= JOYSTICK[name]
            link.Command("JOYSTICK",words[0],"{0:X}".format(bits))
            time.sleep(0.15)
            link.Command("JOYSTICK",words[0],"0")
            time.sleep(0.03)
    elif command == "mouse":
        Need(words,2,3,"mouse <across> <down> [buttons]")
        link.Command("MOUSE",*[ "{0:X}".format(int(w) & 0xFFFF) for w in words ])
    elif command == "machine":
        Need(words,0,1,"machine [1200 | 500 | 32]")
        if words:
            words[0] = words[0].upper().lstrip("ACD")
            if words[0] not in ("1200","500","32"): raise ControlError("It can be 1200, 500 or 32")
            link.Command("MACHINE","{0:X}".format(int(words[0])));time.sleep(0.5)
        is_ = int(link.Command("MACHINE"),16);print("A CD32" if is_ == 32 else "An A{0}".format(is_))
        if words and str(is_) != words[0]: raise ControlError("The other's ROM isn't in /roms/amiga")
    elif command == "build":
        Need(words,0,4,"build [pal | ntsc] [fast megabytes] [chip K] [0 | 1 : the directory drive]")
        if words: words[0] = "1" if words[0].lower() == "ntsc" else "0"
        ntsc,fast,chip,files = [ int(n,16) for n in link.Command("BUILD",*[ "{0:X}".format(int(w)) for w in words ]).split() ]
        print("{0}, {1}M of fast RAM, {2}K of chip RAM as an A500, and {3} directory drive{4}".format("NTSC" if ntsc else "PAL",fast,chip,"the" if files else "no"," : from reset cold" if words else ""))
    elif command == "turbo":
        Need(words,0,1,"turbo [n]")
        print("The CPU : {0} times".format(int(link.Command("TURBO",*words),16)))
    elif command == "disk":
        Need(words,0,2,"disk [drive] [file]")
        for drive in [ int(words[0]) ] if words else range(4):
            name = link.Command("DISK","{0:X}".format(drive),*[ Name(w) for w in words[1:] ],timeout = 60)
            print("DF{0} : {1}".format(drive,bytes.fromhex(name).decode("utf-8") or "empty"))
    elif command == "cd":
        Need(words,0,1,"cd [file]")
        print("CD : "+(bytes.fromhex(link.Command("CD",*[ Name(w) for w in words ],timeout = 60)).decode("utf-8") or "none"))
    elif command == "drive":
        Need(words,0,2,"drive [drive] [file]")
        for drive in [ int(words[0]) ] if words else range(2):
            name = link.Command("DRIVE","{0:X}".format(drive),*[ Name(w) for w in words[1:] ],timeout = 60)
            print("Hard drive {0} : {1}".format(drive,bytes.fromhex(name).decode("utf-8") or "none"))
    elif command == "chips":
        Need(words,0,0,"chips")
        for i,(n,v) in enumerate(zip(CHIPS,link.Command("CHIPS").split())): print("{0:8} {1}".format(n,v),end = "\n" if i % 6 == 5 else "   ")
        print()
    elif command == "dis":
        Need(words,0,2,"dis [address] [count]")
        address = Number(words[0]) if words else int(link.Command("REGS").split()[16],16)
        for i in range(Number(words[1]) if len(words) > 1 else 20):
            after,text = link.Command("DIS","{0:X}".format(address)).split(" ",1)
            print("{0:06X}  {1}".format(address,text.replace("_"," ")))
            address = int(after,16)
    elif command == "copper":
        Need(words,0,2,"copper [address] [count]")
        address = Number(words[0]) if words else int(link.Command("CHIPS").split()[10],16)
        Copper(link,address,Number(words[1]) if len(words) > 1 else 0x400)
    elif command == "pause":
        link.Command("PAUSE")
    elif command == "resume":
        link.Command("RESUME")
    elif command == "run":
        Need(words,1,1,"run <frames> (decimal)")
        link.Command("RUN","{0:X}".format(int(words[0])))
        WaitFrames(link,args.timeout)
    elif command == "profile":
        Need(words,0,2,"profile [core] [lines]")
        Profile(link,"1" in words,"lines" in words)
    elif command == "speed":
        Need(words,0,1,"speed [n]")
        n = int(link.Command("SPEED",*["{0:X}".format(int(w)) for w in words]),16)
        print("Flat out" if n == 0 else "{0} times real speed".format(n))
    elif command == "network":
        Need(words,0,0,"network")
        state,address = (link.Command("NETWORK").split(" ",1) + [""])[:2]
        print(address or ("Off","Not working","No cable","No address yet","Ready")[int(state,16)])
    elif command == "status":
        paused,left,frames = link.Command("STATUS").split()
        print("{0}, {1} frames run".format("Paused" if paused == "1" else "Running",int(frames,16)))
    elif command == "regs":
        for setting in words:
            if "=" not in setting:
                raise ControlError("usage : regs [reg=value ...]")
            reg,value = setting.split("=",1)
            link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))
        values = link.Command("REGS").split()
        for at in (0,8): print("  ".join("{0}={1}".format(n,v) for n,v in zip(REGISTERS[at:at + 8],values[at:at + 8])))
        sr = int(values[17],16)
        print("PC={0}  SR={1}  {2}  {3} interrupts {4}".format(values[16],values[17],"".join(c if sr & (16 >> i) else "." for i,c in enumerate("XNZVC")),"supervisor" if sr & 0x2000 else "user",(sr >> 8) & 7))
    elif command == "peek":
        Need(words,1,2,"peek <address> [count]")
        address = Number(words[0])
        Dump(address,ReadMemory(link,address,Number(words[1]) if len(words) > 1 else 0x40))
    elif command == "poke":
        Need(words,2,999,"poke <address> <byte> ...")
        WriteMemory(link,Number(words[0]),bytes(Number(w) & 0xFF for w in words[1:]))
    elif command == "io":
        Need(words,1,2,"io <register> [value]")
        print(link.Command("IO","{0:X}".format(CUSTOM[words[0].lower()] if words[0].lower() in CUSTOM else Number(words[0])),*[ "{0:X}".format(Number(w)) for w in words[1:] ]))
    elif command == "type":
        Need(words,1,999,"type <text>")
        TypeText(link," ".join(words))
    elif command == "key":
        Need(words,1,999,"key <keys> ...")
        for keys in words:
            PressKeys(link,keys,0.08)
            time.sleep(0.04)
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        local = words[0] if words else "shot.png"
        SavePNG(local,Picture(link))
        print(local)
    elif command == "bench":
        Need(words,0,1,"bench [seconds]")
        Measure(link,float(words[0]) if words else 10,0,False)
    elif command == "cores":
        Need(words,0,2,"cores [seconds] [speed]")
        Measure(link,float(words[0]) if words else 10,int(words[1]) if len(words) > 1 else 1,True)
    else:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except ValueError as e:                                                     # (A count, speed or player.)
        print("Error : not a number :",e,file = sys.stderr)
        sys.exit(1)
    except (FileNotFoundError,PermissionError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
