; *******************************************************************************************
;
;       Name :      cd32.asm
;       Purpose :   Uses all that a CD32 has more than an A1200, by its own libraries (cd32.py).
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       A disk that starts itself. What it finds is left at $60000 in chip RAM :
;
;       +0 "DONE", +4 Akiko's identity, +8 planes of 32 pixels, +40 32 more, +72 the kept memory before (16 bytes), +88 what
;       storing gave, +92 it after, +108 how many things the pad said, +112 those, +240 the CD : the errors of opening, contents, reading,
;       playing (a byte each), +244 8 entries of 6 bytes, +292 where it was while playing (12 bytes), +304 2048 bytes read
;
WHERE           equ     $60000
_OpenDevice     equ     -444
_DoIO           equ     -456
_SendIO         equ     -462
_WaitIO         equ     -474
_OpenLibrary    equ     -552
_CreateIO       equ     -654
_CreatePort     equ     -666
_AllocMem       equ     -198
_Disable        equ     -120

        cpu     68020
        org     0
        dc.b    "DOS",0
        dc.l    0,880                       ; cd32.py puts the checksum in
        lea     io(pc),a5
        move.l  a1,(a5)
        move.l  #8192,d0
        moveq   #2,d1
        jsr     _AllocMem(a6)
        move.l  (a5),a1
        move.l  d0,(a5)
        move.w  #2,28(a1)                   ; Read
        move.l  #8192,36(a1)
        move.l  d0,40(a1)
        move.l  #1024,44(a1)
        jsr     _DoIO(a6)
        move.l  (a5),a0
        jmp     (a0)
io:     dc.l    0
        org     1024

main:   lea     results(pc),a4
        move.l  a4,a0
        move.w  #2352-1,d0
clear:  clr.b   (a0)+
        dbra    d0,clear
        move.l  $B80000,4(a4)
        lea     8(a4),a0                    ; Pixels to planes, twice
        moveq   #11,d2
        moveq   #1,d3
again:  moveq   #7,d0
long:   moveq   #3,d1
byte:   lsl.l   #8,d4
        move.b  d2,d4
        add.b   #37,d2
        dbra    d1,byte
        move.l  d4,$B80038
        dbra    d0,long
        moveq   #7,d0
plane:  move.l  $B80038,(a0)+
        dbra    d0,plane
        dbra    d3,again

        lea     nvname(pc),a1               ; The memory that is kept
        moveq   #40,d0
        jsr     _OpenLibrary(a6)
        move.l  d0,d7
        lea     72(a4),a3
        bsr     getnv
        exg     d7,a6
        lea     app(pc),a0
        lea     item(pc),a1
        lea     kept(pc),a2
        moveq   #2,d0                       ; Tens of bytes
        moveq   #0,d1
        jsr     -42(a6)                     ; StoreNV
        move.l  d0,88(a4)
        exg     d7,a6
        lea     92(a4),a3
        bsr     getnv

        jsr     _CreatePort(a6)             ; The CD
        move.l  d0,a0
        moveq   #48,d0
        jsr     _CreateIO(a6)
        move.l  d0,a3
        lea     cdname(pc),a0
        moveq   #0,d0
        moveq   #0,d1
        move.l  a3,a1
        jsr     _OpenDevice(a6)
        move.b  d0,240(a4)
        bne     pad
        moveq   #35,d0                      ; Its contents, by sector
        lea     244(a4),a0
        moveq   #0,d1
        moveq   #8,d2
        bsr     cd
        move.b  d0,241(a4)
        moveq   #2,d0                       ; Sector 16
        lea     304(a4),a0
        move.l  #16*2048,d1
        move.l  #2048,d2
        bsr     cd
        move.b  d0,242(a4)
        move.w  #37,28(a3)                  ; Play track 2
        clr.l   40(a3)
        moveq   #2,d0
        move.l  d0,44(a3)
        moveq   #1,d0
        move.l  d0,36(a3)
        move.l  a3,a1
        jsr     _SendIO(a6)
        move.w  #150,d0
        bsr     frames
        lea     other(pc),a0                ; Where it is needs a request of its own
        move.l  a3,a1
        moveq   #11,d0
copyio: move.l  (a1)+,(a0)+
        dbra    d0,copyio
        move.l  a3,-(sp)
        lea     other(pc),a3
        moveq   #43,d0
        lea     292(a4),a0
        moveq   #0,d1
        moveq   #0,d2
        bsr     cd
        move.l  (sp)+,a3
        move.l  a3,a1
        jsr     _WaitIO(a6)
        move.b  31(a3),243(a4)

pad:    lea     padname(pc),a1              ; The pad : each thing it says that isn't what it said before
        moveq   #40,d0
        jsr     _OpenLibrary(a6)
        move.l  a6,d7
        move.l  d0,a6
        lea     112(a4),a3
        moveq   #-1,d5
        move.w  #700,d6
look:   moveq   #1,d0
        jsr     -30(a6)                     ; ReadJoyPort
        cmp.l   d5,d0
        beq.s   same
        move.l  d0,d5
        cmp.w   #32,110(a4)
        bcc.s   same
        move.l  d0,(a3)+
        addq.w  #1,110(a4)
same:   moveq   #1,d0
        bsr     frames
        dbra    d6,look

        move.l  d7,a6
        jsr     _Disable(a6)
        lea     WHERE,a1
        move.w  #(2352/4)-1,d0
copy:   move.l  (a4)+,(a1)+
        dbra    d0,copy
        move.l  #"DONE",WHERE
stop:   bra.s   stop

cd:     move.w  d0,28(a3)                   ; Do command D0 with A0, D1 (offset) and D2 (length). D0 : its error
        move.l  a0,40(a3)
        move.l  d1,44(a3)
        move.l  d2,36(a3)
        clr.b   30(a3)
        move.l  a3,a1
        jsr     _DoIO(a6)
        rts

getnv:  exg     d7,a6                       ; 16 bytes of it to A3
        lea     app(pc),a0
        lea     item(pc),a1
        moveq   #0,d1
        jsr     -30(a6)                     ; GetCopyNV
        exg     d7,a6
        tst.l   d0
        beq.s   nonv
        move.l  d0,a0
        moveq   #3,d0
nv:     move.l  (a0)+,(a3)+
        dbra    d0,nv
nonv:   rts

frames: movem.l d1/a0,-(sp)                 ; Wait for D0 of them
        lea     $DFF004,a0
low:    move.l  (a0),d1
        and.l   #$1FF00,d1
        cmp.l   #$10000,d1
        bne.s   low
high:   move.l  (a0),d1
        and.l   #$1FF00,d1
        cmp.l   #$10000,d1
        beq.s   high
        subq.w  #1,d0
        bne.s   low
        movem.l (sp)+,d1/a0
        rts

nvname: dc.b    "nonvolatile.library",0
padname: dc.b   "lowlevel.library",0
cdname: dc.b    "cd.device",0
app:    dc.b    "cd32test",0
item:   dc.b    "score",0
kept:   dc.b    "What a game kept, 20"
        align   4
other:  ds.b    64
results: ds.b   2352
        org     9215
        dc.b    0
        end
