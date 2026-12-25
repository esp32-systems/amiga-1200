; *******************************************************************************************
;
;       Name :      collide.asm
;       Purpose :   Collisions, read by the CPU (pictures.py collide).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       Collisions, read by the CPU : each case puts sprites and planes in place, waits for a frame, and keeps CLXDAT at $400.
;
        cpu     68020
        supmode on
        org     $F80000
        dc.w    $1114,$4EF9
        dc.l    start
start:  lea     $DFF000,a5
        move.w  #$7FFF,$09A(a5)
        move.w  #$7FFF,$096(a5)
        move.b  #3,$BFE201
        move.b  #2,$BFE001
        lea     $400,a4                     ; The results
        lea     $4000,a0                    ; Planes : 1 has a bar in the middle, 2 another
        move.w  #255,d0
fill:   move.l  #0,(a0)+
        move.l  #0,(a0)+
        move.l  #$0000FFFF,(a0)+
        move.l  #0,(a0)+
        move.l  #0,(a0)+
        dbra    d0,fill
        lea     $8000,a0
        move.w  #255,d0
fill2:  move.l  #0,(a0)+
        move.l  #0,(a0)+
        move.l  #$00FFFF00,(a0)+
        move.l  #0,(a0)+
        move.l  #0,(a0)+
        dbra    d0,fill2
        lea     cases(pc),a3
next:   move.w  (a3)+,d7                    ; CLXCON, $FFFF ends
        cmp.w   #$FFFF,d7
        beq     done
        lea     $6000,a1                    ; 8 sprites, 8 longs each
        moveq   #7,d1
        lea     $120(a5),a2
sprite: move.w  (a3)+,d2                    ; Across, 0 for none
        move.l  a1,(a2)+
        move.l  a1,-(sp)
        tst.w   d2
        beq.s   none
        or.w    #$8000,d2
        move.w  d2,(a1)+
        move.w  #$8200,(a1)+
        move.l  #$FFFF0000,(a1)+
        move.l  #$FFFF0000,(a1)+
none:   clr.l   (a1)+
        move.l  (sp)+,a1
        lea     32(a1),a1
        dbra    d1,sprite
        lea     copper(pc),a0
        lea     $3000,a1
        moveq   #59,d0
cop:    move.l  (a0)+,(a1)+
        dbra    d0,cop
        lea     $120(a5),a2
        move.l  #$3000,$080(a5)
        move.w  d7,$098(a5)
        bsr     frame
        move.w  #0,$088(a5)
        move.w  #$83A0,$096(a5)
        bsr     frame
        bsr     frame
        move.w  $00E(a5),d0
        bsr     frame
        move.w  $00E(a5),d0
        move.w  d0,(a4)+
        bra     next
done:   move.w  #$1234,(a4)+
        lea     $4000,a0                    ; Then show them : a word of each, 8 lines high
        move.w  #5119,d0
clear:  clr.l   (a0)+
        dbra    d0,clear
        lea     $400,a4
        lea     $4000,a0
        moveq   #17,d1
show:   move.w  (a4)+,d2
        moveq   #7,d0
row:    move.w  d2,(a0)
        lea     40(a0),a0
        dbra    d0,row
        dbra    d1,show
        move.w  #$0020,$096(a5)
        move.l  #$01001200,$3000+30*4       ; (Only one plane)
        move.w  #$000,$180(a5)
        move.w  #$FFF,$182(a5)
hang:   bra.s   hang
frame:  move.l  $004(a5),d0
        and.l   #$1FF00,d0
        cmp.l   #$12000,d0
        bne.s   frame
f2:     move.l  $004(a5),d0
        and.l   #$1FF00,d0
        cmp.l   #$12000,d0
        beq.s   f2
        rts
copper: dc.w    $0120,0,$0122,$6000,$0124,0,$0126,$6020,$0128,0,$012A,$6040,$012C,0,$012E,$6060
        dc.w    $0130,0,$0132,$6080,$0134,0,$0136,$60A0,$0138,0,$013A,$60C0,$013C,0,$013E,$60E0
        dc.w    $00E0,0,$00E2,$4000,$00E4,0,$00E6,$8000
        dc.w    $008E,$2C81,$0090,$2CC1,$0092,$0038,$0094,$00D0,$0100,$2200,$0102,0,$0104,$0024,$0108,0,$010A,0,$01FC,0,$0106,$0C00
        dc.w    $FFFF,$FFFE
        dc.w    $FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE
        dc.w    $FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE
        dc.w    $FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE,$FFFF,$FFFE
cases:  dc.w    $0041, $50,0,0,0,0,0,0,0
        dc.w    $0041, $6A,0,0,0,0,0,0,0
        dc.w    $00C3, $50,0,$50,0,0,0,0,0
        dc.w    $00C3, $50,0,0,0,$54,0,0,0
        dc.w    $00C3, $50,0,0,0,0,0,$57,0
        dc.w    $00C3, 0,0,$50,0,$50,0,0,0
        dc.w    $00C3, 0,0,$50,0,0,0,$50,0
        dc.w    $00C3, 0,0,0,0,$50,0,$50,0
        dc.w    $00C3, 0,$50,$50,0,0,0,0,0
        dc.w    $10C3, 0,$50,$50,0,0,0,0,0
        dc.w    $80C3, 0,0,$50,0,0,0,0,$50
        dc.w    $0082, 0,0,$6C,0,0,0,0,0
        dc.w    $0080, 0,0,$6C,0,0,0,0,0
        dc.w    $0000, 0,0,0,0,0,0,0,0
        dc.w    $00C3, 0,0,0,0,$74,0,0,0
        dc.w    $00C3, 0,0,0,0,0,0,0,0
        dc.w    $00C1, 0,0,0,0,0,0,$6D,0
        dc.w    $FFFF
        end
