; *******************************************************************************************
;
;       Name :      programs.asm
;       Purpose :   Programs to time the 68020 with. Each starts on a multiple of $100.
;       Date :      24th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************

        cpu     68020
        org     $1000

;       A short loop, all in the cache and in registers : the hardest to keep up with.

short:  move.w  #1000,d7
sloop:  add.l   d0,d1
        eor.l   d1,d2
        lsr.l   #3,d2
        addq.l  #5,d0
        sub.w   d2,d3
        dbra    d7,sloop
        bra.w   short

;       Ordinary code : a list of things with positions, moved, tested and counted by a subroutine.

        org     $1100
things: lea     $20000,a0
        lea     $30000,a1
        moveq   #63,d7
tloop:  move.l  a0,-(a7)
        bsr.s   thing
        move.l  (a7)+,a0
        lea     32(a0),a0
        dbra    d7,tloop
        bra.s   things
thing:  movem.l d2-d4/a2,-(a7)
        move.w  (a0),d0
        add.w   4(a0),d0
        cmp.w   #320,d0
        blt.s   inside
        neg.w   4(a0)
        moveq   #0,d0
inside: move.w  d0,(a0)
        move.w  2(a0),d1
        add.w   6(a0),d1
        and.w   #255,d1
        move.w  d1,2(a0)
        mulu.w  #40,d1
        lsr.w   #3,d0
        add.w   d0,d1
        lea     0(a1,d1.w),a2
        btst    #3,8(a0)
        beq.s   none
        addq.l  #1,12(a0)
        or.b    d0,(a2)
none:   move.b  9(a0),d2
        ext.w   d2
        move.l  tabl(pc,d2.w*4),d3
        add.l   d3,16(a0)
        movem.l (a7)+,d2-d4/a2
        rts
tabl:   dc.l    1,2,3,4,5,6,7,8

;       Copying memory.

        org     $1200
copy:   lea     $40000,a0
        lea     $80000,a1
        move.w  #8191,d0
cloop:  move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        dbra    d0,cloop
        bra.s   copy

;       Multiplying and indexing, as 3D does.

        org     $1300
three:  lea     $20000,a0
        lea     $60000,a1
        move.w  #255,d7
mloop:  movem.w (a0)+,d0-d2
        muls.w  d3,d0
        muls.w  d4,d1
        add.l   d1,d0
        muls.w  d5,d2
        add.l   d2,d0
        swap    d0
        move.w  d0,(a1)+
        move.w  (a1,d7.w*2),d6
        add.w   d6,d5
        dbra    d7,mloop
        bra.s   three
