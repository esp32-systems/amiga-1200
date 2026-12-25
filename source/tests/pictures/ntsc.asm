; *******************************************************************************************
;
;       Name :      ntsc.asm
;       Purpose :   How long lines and frames are, NTSC and PAL (ntsc.py).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       Timed with a CIA, whose clock is 5 colour clocks. Then the same with BEAMCON0 saying PAL, and NTSC, which the first
;       Agnus takes no notice of. Shown as memory.asm does, after a word that says where it is. ntsc.py has the names.
;
        cpu     68000
        supmode on
        org     $F80000
        dc.w    $1114,$4EF9
        dc.l    start
start:  lea     $DFF000,a5
        lea     $7F000,sp
        move.w  #$7FFF,$09A(a5)
        move.w  #$7FFF,$096(a5)
        move.b  #3,$BFE201
        move.b  #2,$BFE001
        lea     $400,a6
        move.w  #$A5C3,(a6)+
        move.w  #$8000,$02A(a5)             ; VPOSW : long frames
        bsr     measure
        move.w  #$0020,$1DC(a5)
        bsr     measure
        move.w  #$0000,$1DC(a5)
        bsr     measure
        lea     $20000,a0                   ; Show them
        move.w  #5119,d0
clear:  clr.l   (a0)+
        dbra    d0,clear
        lea     $400,a4
        lea     $20000,a0
        moveq   #31,d1
show:   move.w  (a4)+,d2
        moveq   #3,d0
row:    move.w  d2,(a0)
        lea     40(a0),a0
        dbra    d0,row
        dbra    d1,show
        lea     copper(pc),a0
        lea     $1000,a1
        moveq   #31,d1
cop:    move.l  (a0)+,(a1)+
        dbra    d1,cop
        move.l  #$1000,$080(a5)
        move.w  #0,$088(a5)
        move.w  #$8380,$096(a5)
        move.w  #$000,$180(a5)
        move.w  #$FFF,$182(a5)
hang:   bra.s   hang
;
;       VPOSR, the last line, 5 frames, 100 lines, and which lines are long (LOL) in 8
;
measure:bsr     top
        bsr     top
        bsr     top
        move.w  $004(a5),(a6)+
        moveq   #0,d3
last:   move.l  $004(a5),d0
        lsr.l   #8,d0
        and.w   #$1FF,d0
        cmp.w   d3,d0
        blt.s   passed
        move.w  d0,d3
        bra.s   last
passed: move.w  d3,(a6)+
        bsr     top
        bsr     begin
        moveq   #4,d5
five:   bsr     top
        dbra    d5,five
        bsr     finish
        move.w  #100,d4
        bsr     line
        bsr     begin
        move.w  #200,d4
        bsr     line
        bsr     finish
        moveq   #0,d6
        moveq   #7,d5
        move.w  #100,d4
lol:    bsr     line
        move.w  $004(a5),d0
        add.w   d6,d6
        btst    #7,d0
        beq.s   short
        addq.w  #1,d6
short:  addq.w  #1,d4
        dbra    d5,lol
        cmp.w   #$55,d6                     ; (Which is first is chance)
        bne.s   same
        move.w  #$AA,d6
same:   move.w  d6,(a6)+
        rts
top:    move.w  #$0020,$09C(a5)             ; A frame's start : the interrupt's request
        move.w  #$0020,$09C(a5)
topwait:move.w  $01E(a5),d0
        btst    #5,d0
        beq.s   topwait
        rts
line:   move.l  $004(a5),d0
        lsr.l   #8,d0
        and.w   #$1FF,d0
        cmp.w   d4,d0
        bne.s   line
        rts
begin:  move.b  #0,$BFEE01
        move.b  #$FF,$BFE401
        move.b  #$FF,$BFE501
        move.b  #$11,$BFEE01
        rts
finish: move.b  #0,$BFEE01
        moveq   #0,d0
        move.b  $BFE501,d0
        lsl.w   #8,d0
        move.b  $BFE401,d0
        not.w   d0
        move.w  d0,(a6)+
        rts
copper: dc.w    $0100,$1200,$00E0,2,$00E2,0,$008E,$2C81,$0090,$F4C1,$0092,$0038,$0094,$00D0
        dc.w    $0102,0,$0104,0,$0108,0,$010A,0
        rept    40
        dc.w    $FFFF,$FFFE
        endm
        end
