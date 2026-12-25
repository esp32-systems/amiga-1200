; *******************************************************************************************
;
;       Name :      times.asm
;       Purpose :   How long things take (times.py).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       How long things take, in the CIA's clocks (709,379 a second), shown as a word each, 4 lines high. times.py has the names.
;
        ifdef   OLD                         ; An A500's : it has no cache, and no scaled index
        cpu     68000
        elseif
        cpu     68020
        endif
        supmode on
        org     $F80000
        dc.w    $1114,$4EF9
        dc.l    start
flag:   dc.w    0                           ; 1 for the cache on (times.py puts it there)
start:  lea     $DFF000,a5
        lea     $1FF00,sp
        moveq   #9,d0                       ; The cache emptied, and on or off
        and.w   flag(pc),d0
        or.w    #8,d0
        ifndef  OLD
        movec   d0,cacr
        endif
        move.w  #$7FFF,$09A(a5)
        move.w  #$7FFF,$096(a5)
        move.b  #3,$BFE201
        move.b  #2,$BFE001
        lea     code(pc),a0                 ; It all runs in chip RAM, as a program does
        lea     $2000,a1
        move.w  #$7FF,d0
copy:   move.l  (a0)+,(a1)+
        dbra    d0,copy
        jmp     $2000
;
;       A test : from here to the next label, between two calls.
;
code:   phase   $2000
        lea     $400,a6                     ; The results
        move.w  #$8240,$096(a5)
        lea     tests,a4
        lea     screen0,a3
nextset:
        move.l  a4,-(sp)
loop:   move.l  (a4)+,d0
        beq.s   setdone
        move.l  d0,a0
        bsr     line0
        move.b  #0,$BFDE00                  ; CIA B's timer A, stopped, then from $FFFF
        move.b  #$FF,$BFD400
        move.b  #$FF,$BFD500
        move.b  #$19,$BFDE00
        jsr     (a0)
        move.b  #0,$BFDE00
        moveq   #0,d0
        move.b  $BFD500,d0
        lsl.w   #8,d0
        move.b  $BFD400,d0
        not.w   d0
        move.w  d0,(a6)+
        bra.s   loop
setdone:
        move.l  (sp)+,a4
        move.l  (a3)+,d0                    ; Again with a picture : 4 low planes, then 4 high
        beq.s   finished
        lea     copper(pc),a0
        lea     $1000,a1
        moveq   #31,d1
cop:    move.l  (a0)+,(a1)+
        dbra    d1,cop
        move.l  d0,$1000
        move.l  #$1000,$080(a5)
        bsr     line0
        move.w  #0,$088(a5)
        move.w  #$8380,$096(a5)
        bsr     line0
        bra     nextset

finished:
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
        move.l  #$01001200,$1000
        move.w  #$000,$180(a5)
        move.w  #$FFF,$182(a5)
        cmp.w   d0,d0
hang:   bra.s   hang

line0:  move.l  $004(a5),d0                 ; Line 60, in the picture
        and.l   #$1FF00,d0
        cmp.l   #$03C00,d0
        bne.s   line0
        rts

screen0: dc.l   $01004200,$0100C200,0
tests:  dc.l    empty,short,nops,read,write,copyw,copyl,regs,mul,div,shift,calls,ciar,fixed,clearb,copyb,cookie,lines,both,indirect,bits,0

empty:  rts
short:  move.w  #999,d0
s1:     dbra    d0,s1
        rts
nops:   moveq   #9,d0
n1:     rept    100
        nop
        endm
        dbra    d0,n1
        rts
read:   lea     $30000,a0
        moveq   #9,d0
r1:     rept    100
        move.w  (a0)+,d1
        endm
        dbra    d0,r1
        rts
write:  lea     $30000,a0
        moveq   #9,d0
w1:     rept    100
        move.w  d1,(a0)+
        endm
        dbra    d0,w1
        rts
copyw:  lea     $30000,a0
        lea     $38000,a1
        move.w  #499,d0
c1:     move.w  (a0)+,(a1)+
        dbra    d0,c1
        rts
copyl:  lea     $30000,a0
        lea     $38000,a1
        move.w  #499,d0
c2:     move.l  (a0)+,(a1)+
        dbra    d0,c2
        rts
regs:   move.w  #499,d0
g1:     tst.w   $002(a5)
        dbra    d0,g1
        rts
mul:    move.w  #199,d0
        move.w  #$1234,d2
m1:     move.w  d2,d1
        mulu.w  #$5678,d1
        dbra    d0,m1
        rts
div:    move.w  #199,d0
d1x:    move.l  #$123456,d1
        divu.w  #$5678,d1
        dbra    d0,d1x
        rts
shift:  move.w  #499,d0
h1:     lsl.l   #8,d1
        add.l   d1,d2
        eor.w   d2,d3
        dbra    d0,h1
        rts
calls:  move.w  #199,d0
a1x:    bsr.s   a2x
        dbra    d0,a1x
        rts
a2x:    movem.l d2-d5/a2-a3,-(sp)
        movem.l (sp)+,d2-d5/a2-a3
        rts
ciar:   move.w  #99,d0
i1:     tst.b   $BFE001
        dbra    d0,i1
        rts
fixed:  move.w  #199,d0
f1:     move.w  $30000,d1
        add.w   $30002,d1
        move.w  d1,$30004
        dbra    d0,f1
        rts

setup:  move.l  #$FFFFFFFF,$044(a5)
        move.l  #$30000,$050(a5)
        move.l  #$38000,$04C(a5)
        move.l  #$3C000,$048(a5)
        move.l  #$3C000,$054(a5)
        clr.l   $060(a5)
        clr.l   $064(a5)
        rts
clearb: bsr.w   setup
        move.l  #$01000000,$040(a5)
        move.w  #(100<<6)|20,$058(a5)
        nop
wait:   btst    #6,$002(a5)
        bne.s   wait
        rts
copyb:  bsr.w   setup
        move.l  #$09F00000,$040(a5)
        move.w  #(100<<6)|20,$058(a5)
        bra.w   wait
cookie: bsr.w   setup
        move.l  #$0FCA0000,$040(a5)
        move.w  #(100<<6)|20,$058(a5)
        bra.w   wait
lines:  bsr.w   setup
        move.l  #$0BCA0001,$040(a5)
        move.l  #$FFFF8000,$072(a5)
        move.w  #(500<<6)|2,$058(a5)
        bra.w   wait
both:   bsr.w   setup                       ; A blit while the CPU copies
        move.l  #$0FCA0000,$040(a5)
        move.w  #(200<<6)|20,$058(a5)
        bra     copyl
indirect:
        lea     $30000,a0
        moveq   #0,d1
        move.w  #299,d0
j1:     ifdef   OLD
        move.w  4(a0,d1.w),d2
        elseif
        move.w  4(a0,d1.w*2),d2
        endif
        add.w   d2,8(a0)
        ifdef   OLD
        addq.w  #2,d1
        elseif
        addq.w  #1,d1
        endif
        dbra    d0,j1
        rts
bits:   move.w  #299,d0
k1:     btst    #3,d1
        bne.s   k2
        addq.w  #1,d2
k2:     cmp.w   d2,d3
        beq.s   k3
        moveq   #5,d4
k3:     dbra    d0,k1
        rts

copper: dc.w    $0100,$1200,$00E0,2,$00E2,0,$00E4,2,$00E6,0,$00E8,2,$00EA,0,$00EC,2,$00EE,0,$008E,$2C81,$0090,$2CC1,$0092,$0038,$0094,$00D0
        dc.w    $0102,0,$0104,0,$0108,0,$010A,0,$01FC,0,$0106,$0C00
        dc.w    $FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE
        dephase
        end
