#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      onboard.py
#       Purpose :   Play a game on the board by a list of what to press, and measure it.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       onboard.py "/software/amiga-1200/games/Name.zip" disks "15:key return,20:joy 2 fire,60:cores 5,65:shot a.png,66:profile"
#
#       Games want the joystick in port 2, so "joy 2 fire". Seconds, and one of control.py's commands. The disks are the ZIP's, put in the drives from DF0 : "1234" or "6123".
#
import os,subprocess,sys,time
CONTROL = [ sys.executable,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts/control.py") ]
def Do(*words): return subprocess.run(CONTROL + list(words),capture_output = True,text = True).stdout
name,disks,todo = sys.argv[1:4]
for i in range(4): Do("disk",str(i),"{0}#{1}".format(name,disks[i]) if i < len(disks) else "-")
Do("reset","cold");began = time.time()
for item in todo.split(","):
    when,what = item.split(":",1)
    time.sleep(max(0,began + float(when) - time.time()))
    said = Do(*what.split())
    if what.split()[0] not in ("key","joy","mouse"): print("{0:5.1f} {1}\n{2}".format(time.time() - began,what,said.rstrip()))
