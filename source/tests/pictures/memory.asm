; *******************************************************************************************
;
;       Name :      memory.asm
;       Purpose :   What is where in an A500's memory (memory.py).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       Each address has its own number written, and then all are read. Those that are the same memory read the same. Then what
;       some registers say. Shown as a word each, 4 lines high, as times.asm does. memory.py has the names, in the same order.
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
        lea     code(pc),a0                 ; In chip RAM
        lea     $2000,a1
        move.w  #$1FF,d0
copy:   move.l  (a0)+,(a1)+
        dbra    d0,copy
        jmp     $2000
code:   phase   $2000
        lea     places,a0
        move.w  #$1001,d0
put:    move.l  (a0)+,d1
        beq.s   putdone
        move.l  d1,a1
        move.w  d0,(a1)
        addq.w  #1,d0
        bra.s   put
putdone:
        lea     places,a0
        lea     $400,a6
get:    move.l  (a0)+,d1
        beq.s   getdone
        move.l  d1,a1
        move.w  (a1),d2
        move.w  d2,(a6)+
        bra.s   get
getdone:
        lea     ports,a0
port:   move.l  (a0)+,d1
        beq.s   ported
        move.l  d1,a1
        move.w  (a1),(a6)+
        bra.s   port
ported: move.w  $002(a5),(a6)+              ; The blitter : DMACONR before a blit, after with its DMA off, and then on
        move.l  #$FFFFFFFF,$044(a5)
        move.l  #$30000,$054(a5)
        move.l  #$01000000,$040(a5)
        clr.w   $066(a5)
        move.w  #(200<<6)|20,$058(a5)
        nop
        nop
        move.w  $002(a5),(a6)+
        move.w  #$8240,$096(a5)
        nop
        nop
        move.w  $002(a5),(a6)+
        move.w  #$0040,$096(a5)             ; Off in the middle of it
        nop
        nop
        move.w  $002(a5),(a6)+
        move.w  #$8240,$096(a5)
wait:   btst    #6,$002(a5)
        bne.s   wait
        lea     $20000,a0                   ; Show them
        move.w  #5119,d0
clear:  clr.l   (a0)+
        dbra    d0,clear
        lea     $400,a4
        lea     $20000,a0
        moveq   #63,d1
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

places: dc.l    $001800,$041800,$081800,$101800,$181800,$1FF800,$201800,$C01800,$C81800,$D01800,$D81800,$A01800,$E01800,$F01800,0
ports:  dc.l    $DFF004,$DFF07C,$DFF07E,$C81004,$D81004,$DA8000,$DE1004,$DD1004,$DC1004,$D71004,$C71004,$DF1004,$DE007C,$C8007C,$E00000,$F00000,$FC0000,0

copper: dc.w    $0100,$1200,$00E0,2,$00E2,0,$008E,$2C81,$0090,$2CC1,$0092,$0038,$0094,$00D0
        dc.w    $0102,0,$0104,0,$0108,0,$010A,0
        rept    40
        dc.w    $FFFF,$FFFE
        endm
        dephase
        end
