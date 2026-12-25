include ../environment/system.make
APPNAME = amiga
CPU_DEBUGGER = 1
ROMFILE = $(ROOTDIR)../firmware/kick31-a1200.rom
RUNDEPS = $(CURDIR)/rom.c
include $(BUILDENVDIR)board.make

$(CURDIR)/rom.c: $(ROMFILE)
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ amiga_rom

prepare: $(CURDIR)/rom.c
