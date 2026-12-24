#!/usr/bin/env python3
# *******************************************************************************************
#
#       Name :      tick.py
#       Purpose :   Tick a box in the plan : tick.py "<start of its text>" ["what was found"]
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************

import sys,os

plan = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../documents/development/plans.md")
lines = open(plan).read().split("\n")
found = [i for i,l in enumerate(lines) if l.startswith("- [ ] " + sys.argv[1])]
if len(found) != 1:
    sys.exit("{0} boxes start with that".format(len(found)))
lines[found[0]] = lines[found[0]].replace("- [ ]","- [x]",1) + (" ({0})".format(sys.argv[2]) if len(sys.argv) > 2 else "")
open(plan,"w").write("\n".join(lines))
print(lines[found[0]])
