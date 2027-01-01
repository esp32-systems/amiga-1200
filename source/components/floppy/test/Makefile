# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests of the floppy drives and archives, on the PC.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************

PARTS = ../..
FLAGS = -O2 -g -fsanitize=address,undefined -Wall -Wno-parentheses -DRUNTIME -DDEBUG $(patsubst %,-I%,$(wildcard $(PARTS)/*/include)) $(patsubst %,-I%,$(wildcard ../../../shared/systems/*/include ../../../shared/parts/*/include))

test: build/disks
	python3 disks.py

build/disks: disks.c $(wildcard ../src/*.c ../include/*.h)
	mkdir -p build
	gcc $(FLAGS) -o $@ disks.c ../src/*.c

clean:
	rm -rf build
