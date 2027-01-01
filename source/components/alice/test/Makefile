# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests of Alice's blitter, on the PC.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************

PARTS = ../..
FLAGS = -O2 -Wall -DRUNTIME -DDEBUG $(patsubst %,-I%,$(wildcard $(PARTS)/*/include)) $(patsubst %,-I%,$(wildcard ../../../shared/systems/*/include ../../../shared/parts/*/include))

test: build/blits
	build/blits 500000 1 & build/blits 500000 2 & build/blits 500000 3 & wait

build/blits: blits.c ../src/blitter.c ../include/alice_module.h
	mkdir -p build
	gcc $(FLAGS) -o $@ blits.c ../src/blitter.c

clean:
	rm -rf build
