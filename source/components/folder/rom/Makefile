# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Make ../src/folder_rom.c, which is kept, so asl is only needed to change it.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
ASL ?= /aux/builds/asl-releases/asl

../src/folder_rom.c: folder.asm
	mkdir -p build
	$(ASL) -q -o build/folder.p folder.asm
	$(dir $(ASL))p2bin -q build/folder.p build/folder.bin
	python3 ../../../scripts/bin2c.py build/folder.bin ../src/folder_rom.c folderROM
