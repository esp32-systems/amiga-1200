; *******************************************************************************************
;
;       Name :      loader.asm
;       Purpose :   The start of each test picture's ROM (pictures.py).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       The start of each test's ROM : copies the picture and its copper list from the ROM to chip RAM, and shows it. The rest
;       of the ROM, from $1000, is : size (long), DMACON, BPLCON0 before it starts, then what goes at $1000 in chip RAM. The
;       copper list is the first thing in it.
;
        cpu     68020
        supmode on
        org     $F80000
        dc.w    $1114,$4EF9
        dc.l    start
start:  lea     $DFF000,a5
        move.w  #$7FFF,$09A(a5)
        move.w  #$7FFF,$096(a5)
        move.w  #$7FFF,$09C(a5)
        move.b  #3,$BFE201                  ; The ROM off chip RAM, the light on
        move.b  #2,$BFE001
        lea     $F81000,a0
        move.l  (a0)+,d0
        move.w  (a0)+,d1
        move.w  (a0)+,d2
        lea     $1000,a1
copy:   move.l  (a0)+,(a1)+
        subq.l  #4,d0
        bgt.s   copy
        move.w  d2,$100(a5)
        move.l  #$1000,$080(a5)
        move.l  #$1000,$084(a5)
wait:   move.l  $004(a5),d0                 ; Line 0, so the first frame is a whole one
        and.l   #$1FF00,d0
        bne.s   wait
        move.w  #0,$088(a5)
        or.w    #$8000,d1
        move.w  d1,$096(a5)
forever:
        bra.s   forever
        end
