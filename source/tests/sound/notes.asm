; *******************************************************************************************
;
;       Name :      notes.asm
;       Purpose :   Plays a table of notes (notes.py).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       Plays the notes in the table at $F81000, made by notes.py. Each is 8 words : channel, period, volume, length in words, where
;       it is, ADKCON, what is odd about it, 0. Odd : 1 the filter is on, 2 fed by the CPU, 4 the channel before it changes it.
;       25 frames of each, then 15 of nothing.
;
        cpu     68020
        supmode on
        org     $F80000
        dc.w    $1114,$4EF9
        dc.l    start
start:  lea     $DFF000,a5
        lea     $1FF00,sp
        move.w  #$7FFF,$09A(a5)
        move.w  #$7FFF,$096(a5)
        move.w  #$7FFF,$09E(a5)
        move.b  #3,$BFE201
        move.b  #2,$BFE001
        lea     $F82000,a0                  ; The waves
        lea     $10000,a1
        move.w  #$7FF,d0
copy:   move.l  (a0)+,(a1)+
        dbra    d0,copy
        moveq   #50,d0
        bsr     frames
        lea     $F81000,a4
next:   move.w  (a4),d0
        bmi     done
        move.w  10(a4),$09E(a5)
        move.b  #2,$BFE001
        btst    #0,13(a4)
        beq.s   nofil
        move.b  #0,$BFE001
nofil:  lsl.w   #4,d0
        lea     $A0(a5,d0.w),a3
        moveq   #0,d1
        move.w  8(a4),d1
        add.l   #$10000,d1
        move.l  d1,(a3)
        move.w  6(a4),4(a3)
        move.w  2(a4),6(a3)
        move.w  4(a4),8(a3)
        moveq   #1,d2
        move.w  (a4),d0
        lsl.w   d0,d2
        btst    #2,13(a4)
        beq.s   nomod
        lea     -16(a3),a2                  ; The one before : 2 words, each for 60000 clocks, long enough to hear
        move.l  #$11000,(a2)
        move.w  #2,4(a2)
        move.w  #60000,6(a2)
        move.w  #0,8(a2)
        move.w  d2,d3
        lsr.w   #1,d3
        or.w    d3,d2
nomod:  btst    #1,13(a4)
        bne.s   byhand
        or.w    #$8200,d2
        move.w  d2,$096(a5)
        moveq   #25,d0
        bsr     frames
        bra.s   quiet

byhand: moveq   #7,d4                       ; The CPU gives each word when it is asked
        move.w  (a4),d0
        add.w   d0,d4
        moveq   #1,d5
        lsl.w   d4,d5
        move.l  d1,a0
        move.w  6(a4),d6
        move.w  #0,d7
        move.w  d5,$09C(a5)
        move.w  (a0)+,10(a3)
        bsr     topof
        moveq   #25,d3
hand:   move.w  $01E(a5),d0
        and.w   d5,d0
        beq.s   hand2
        move.w  d5,$09C(a5)
        addq.w  #1,d7
        cmp.w   d6,d7
        bne.s   same
        moveq   #0,d7
        move.l  d1,a0
same:   move.w  (a0)+,10(a3)
hand2:  btst    #5,$01F(a5)
        beq.s   hand
        move.w  #$20,$09C(a5)
        dbra    d3,hand

quiet:  move.w  #$F,$096(a5)
        move.w  #$FF,$09E(a5)
        moveq   #15,d0
        bsr     frames
        lea     16(a4),a4
        bra     next
done:   bra.s   done

frames: bsr.s   topof
        dbra    d0,frames
        rts
topof:  move.w  #$20,$09C(a5)
tw:     btst    #5,$01F(a5)
        beq.s   tw
        move.w  #$20,$09C(a5)
        rts
        end
