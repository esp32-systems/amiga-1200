#!/bin/bash
# *******************************************************************************************
#
#       Name :      uae.sh
#       Purpose :   FS-UAE's A1200, or A500, without a window, and its picture.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
#
#       uae.sh seconds[,seconds...] out.ppm disk ...
#
#       Its picture at each of those times : out.ppm1 and on, if there are several. GRAB_DO is what to press, and
#       UAE_OPTIONS has more options for it, and UAE_MODEL=500 is an A500. It is silent : its sound is OpenAL's, so SDL's setting alone does not do it.
#
P=$(cd "$(dirname "$0")/../pictures" && pwd);F=$(cd "$(dirname "$0")/../../../build/roms/amiga-1200" && pwd)
seconds=$1;out=$2;shift 2
if [ "$UAE_MODEL" = 500 ]; then model=A500;rom=amiga-os-130.rom; else model=A1200;rom=amiga-os-310-a1200.rom; fi
[ $P/build/grab.so -nt $P/grab.c ] || gcc -shared -fPIC -O2 -o $P/build/grab.so $P/grab.c -ldl
T=$(mktemp -d);trap 'rm -rf $T' EXIT                                       # (What it writes to a disk is kept by the disk's name)
drives=(--save_states_dir=$T --floppy_overlays_dir=$T);n=0;for d in "$@"; do drives+=("--floppy_drive_$n=$(realpath "$d")");n=$((n+1));done
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ALSOFT_DRIVERS=null LD_PRELOAD=$P/build/grab.so GRAB_SECONDS=$seconds GRAB_FILE=$(realpath "$out") timeout $((${seconds##*,} + 40)) \
    fs-uae --base_dir=$P/build/uae --amiga_model=$model --kickstart_file=$F/$rom --fullscreen=0 --window_width=752 --window_height=572 --zoom=full \
    --keep_aspect=0 --video_sync=0 --texture_filter=nearest --floppy_drive_volume=0 --volume=0 --floppy_drive_speed=800 --floppy_drive_count=$((n > 1 ? n : 1)) --initial_input_grab=1 --joystick_port_1=keyboard --writable_floppy_images=0 "${drives[@]}" $UAE_OPTIONS
