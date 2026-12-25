; *******************************************************************************************
;
;       Name :      blits.asm
;       Purpose :   Random blits, compared with FS-UAE's (pictures.py areas lines).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       Random blits, one after another, then a picture of what they made. The table, from $F81000, is made by pictures.py : a
;       count, then for each 13 words : BLTCON0, BLTCON1, masks, a, b, c data, A B C D as offsets, modulos A B C D, size, in the
;       order below. Whether each gave only zeros goes in the bitmap's last lines.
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
        move.w  #$8240,$096(a5)
        lea     $F80800,a0                  ; What they work on : random
        lea     $10000,a1
        move.w  #$27FF,d0
        move.l  #$12345678,d1
fill:   move.l  d1,(a1)+
        rol.l   #5,d1
        add.l   #$9E3779B9,d1
        dbra    d0,fill
        lea     $F81000,a0
        lea     $1A000,a2                   ; The results
        move.w  (a0)+,d7
        subq.w  #1,d7
        moveq   #0,d6
next:   move.w  (a0)+,$040(a5)
        move.w  (a0)+,$042(a5)
        move.w  (a0)+,$044(a5)
        move.w  (a0)+,$046(a5)
        move.w  (a0)+,$074(a5)
        move.w  (a0)+,$072(a5)
        move.w  (a0)+,$070(a5)
        move.l  (a0)+,$050(a5)              ; A B C D
        move.l  (a0)+,$04C(a5)
        move.l  (a0)+,$048(a5)
        move.l  (a0)+,$054(a5)
        move.w  (a0)+,$064(a5)
        move.w  (a0)+,$062(a5)
        move.w  (a0)+,$060(a5)
        move.w  (a0)+,$066(a5)
        move.w  (a0)+,$058(a5)
        tst.w   $002(a5)
wait:   btst    #6,$002(a5)
        bne.s   wait
        move.w  $002(a5),d0
        lsl.l   #1,d6
        btst    #13,d0
        beq.s   some
        addq.l  #1,d6
some:   move.w  d7,d0
        and.w   #31,d0
        bne.s   go
        move.l  d6,(a2)+
go:     dbra    d7,next
        lea     copper(pc),a0
        lea     $1000,a1
        moveq   #15,d0
cop:    move.l  (a0)+,(a1)+
        dbra    d0,cop
        move.l  #$1000,$080(a5)
        move.w  #0,$088(a5)
        move.w  #$8380,$096(a5)
hang:   bra.s   hang
copper: dc.w    $00E0,1,$00E2,0,$008E,$2C81,$0090,$2CC1,$0092,$003C,$0094,$00D4,$0100,$9200,$0102,0,$0104,0,$0108,0,$01FC,0,$0106,$0C00,$0180,$0000,$0182,$0FFF
        dc.w    $FFFF,$FFFE
        end
