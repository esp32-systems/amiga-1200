include ../../environment/system.make
APPNAME = sanity
ASL ?= /aux/builds/asl-releases/asl
P2BIN ?= /aux/builds/asl-releases/p2bin
RUNDEPS = $(CURDIR)/programs.c
include $(BUILDENVDIR)board.make

$(CURDIR)/programs.c: programs.asm
	mkdir -p build
	$(ASL) -q -o build/programs.p programs.asm
	$(P2BIN) build/programs.p build/programs.bin -q -r '$$1000-$$13FF'
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py build/programs.bin $@ programs

prepare: $(CURDIR)/programs.c
