; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      folder.asm
;       Purpose :   The ROM of the board that makes a directory a drive.
;       Date :      25th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Kickstart copies all from "area" to RAM, and calls "point". Later it finds the resident there, and calls "init", which
;       adds the drive SD0. When that is first wanted, or the Amiga starts from it, AmigaDOS runs "handler" as a process, and
;       sends it a packet for each thing to be done. It does none of them : it writes the packet's address to the board, and
;       folder.c has answered it before the next instruction. What only Exec can do is done here, as folder.c can't call it :
;       waiting, replying, and the memory for locks. All of it is for Kickstart 1.3 as well.
;
;       make in this directory makes folder_rom.c of it.
;
        cpu     68000
        supmode on

REGS    equ     $8000                       ; From the start of the board
PACKET  equ     $00                       ; Written : do this packet,
SPARE   equ     $04                       ; memory for the next lock,
VOLUME  equ     $08                       ; the volume (BCPL), when it starts
FREE    equ     $10                       ; Read : a lock's memory that isn't wanted any more, or 0,
USED    equ     $14                       ; not 0 : the memory for the next lock has been used,
MORE    equ     $18                       ; not 0 : it isn't finished. Count this, and write the packet again,
CANBOOT equ     $1C                       ; not 0 : the Amiga can start from it,
MADE    equ     $20                       ; when the volume was made,
NAME    equ     $30                       ; and its name (BCPL)

LOCKSIZE equ    24

        org     $80
area:   dc.b    $90,0                       ; Words, and it is wanted when the board is configured
        dc.w    areaend-area,point-area,boot-area,libname-area,0,0
;
;       When it has been copied. A0 the board, A2 the copy, A3 its ConfigDev, A6 Exec
;
point:  movem.l d1/a0-a1,-(sp)
        move.l  a0,board-area(a2)
        move.l  a3,config-area(a2)
        move.l  a2,d1
        lea     resident+2-area(a2),a1      ; The addresses in the resident were from the start of the area
        add.l   d1,(a1)+
        add.l   d1,(a1)+
        addq.l  #4,a1
        add.l   d1,(a1)+
        add.l   d1,(a1)+
        add.l   d1,(a1)+
        movem.l (sp)+,d1/a0-a1
        moveq   #1,d0
        rts
;
;       Start AmigaDOS, which starts from the first in the list
;
boot:   lea     dosname(pc),a1
        jsr     -96(a6)                     ; FindResident
        tst.l   d0
        beq.s   nodos
        move.l  d0,a0
        move.l  22(a0),a0
        jsr     (a0)
nodos:  rts

resident:
        dc.w    $4AFC
        dc.l    resident-area,areaend-area
        dc.b    1,1,0,10                    ; When it starts from cold, version 1, no type, priority 10
        dc.l    libname-area,libname-area,init-area
;
;       Add the drive
;
init:   movem.l d2/a2-a5,-(sp)
        lea     expname(pc),a1
        moveq   #0,d0
        jsr     -552(a6)                    ; OpenLibrary
        tst.l   d0
        beq     noinit
        move.l  d0,a4
        moveq   #64,d0                      ; A DeviceNode, and a BootNode after it
        move.l  #$10001,d1
        jsr     -198(a6)                    ; AllocMem
        tst.l   d0
        beq     noinit
        move.l  d0,a2
        move.l  #4000,20(a2)                ; Its stack, and priority
        move.l  #10,24(a2)
        lea     segment(pc),a0
        move.l  a0,d0
        lsr.l   #2,d0
        move.l  d0,32(a2)
        moveq   #-1,d0                      ; It isn't BCPL
        move.l  d0,36(a2)
        lea     drive(pc),a0
        move.l  a0,d0
        lsr.l   #2,d0
        move.l  d0,40(a2)
        move.l  config(pc),a3
        bclr    #1,14(a3)                   ; The board has its driver
        move.l  board(pc),a5
        add.l   #REGS,a5
        moveq   #0,d2
        tst.l   CANBOOT(a5)
        bne.s   starts
        moveq   #-128,d2
        suba.l  a3,a3
starts: cmp.w   #36,20(a4)
        blt.s   older
        move.l  d2,d0
        moveq   #1,d1                       ; Its process is to be there from the start
        move.l  a2,a0
        move.l  a3,a1
        exg     a4,a6                       ; It has to have its own base in A6
        jsr     -36(a6)                     ; AddBootNode
        exg     a4,a6
        bra.s   noinit
older:  lea     44(a2),a1                   ; Kickstart 1.3 has to have it done by hand
        move.b  #16,8(a1)
        move.b  d2,9(a1)
        move.l  a3,10(a1)
        move.w  #1,14(a1)
        move.l  a2,16(a1)
        lea     74(a4),a0
        jsr     -270(a6)                    ; Enqueue
noinit: movem.l (sp)+,d2/a2-a5
        moveq   #0,d0
        rts

board:  dc.l    0
config: dc.l    0
libname:dc.b    "folder",0
dosname:dc.b    "dos.library",0
expname:dc.b    "expansion.library",0
        align   4
drive:  dc.b    3,"SD0"
;
;       The process. A2 its port, A4 the packet, A5 the board's registers
;
        align   4
        dc.l    (areaend-segment)/4+1
segment:dc.l    0
handler:move.l  4.w,a6
        move.l  board(pc),a5
        add.l   #REGS,a5
        suba.l  a1,a1
        jsr     -294(a6)                    ; FindTask
        move.l  d0,a2
        lea     92(a2),a2
        bsr     get
        move.l  28(a4),d0                   ; The first : where its DeviceNode is
        lsl.l   #2,d0
        move.l  d0,a0
        move.l  a2,8(a0)
        lea     dosname(pc),a1
        moveq   #0,d0
        jsr     -552(a6)                    ; OpenLibrary
        move.l  d0,a3
        moveq   #44,d0
        move.l  #$10001,d1
        jsr     -198(a6)                    ; AllocMem : the volume
        move.l  d0,a1
        moveq   #2,d0
        move.l  d0,4(a1)
        move.l  a2,8(a1)
        move.l  MADE(a5),16(a1)
        move.l  MADE+4(a5),20(a1)
        move.l  MADE+8(a5),24(a1)
        move.l  #$444F5300,32(a1)
        move.l  a5,d0
        add.l   #NAME,d0
        lsr.l   #2,d0
        move.l  d0,40(a1)
        move.l  a1,d1
        lsr.l   #2,d1
        jsr     -132(a6)                    ; Forbid
        move.l  34(a3),a0                   ; DosLibrary, RootNode, DosInfo, and its list
        move.l  24(a0),d0
        lsl.l   #2,d0
        move.l  d0,a0
        move.l  4(a0),(a1)
        move.l  d1,4(a0)
        move.l  d1,VOLUME(a5)
        jsr     -138(a6)                    ; Permit
        bsr.s   memory
        moveq   #-1,d0
        move.l  d0,12(a4)
        clr.l   16(a4)
        bsr.s   reply

next:   bsr.s   get
again:  move.l  a4,PACKET(a5)
        move.l  MORE(a5),d0
        beq.s   done
count:  subq.l  #1,d0
        bne.s   count
        bra.s   again
done:   move.l  FREE(a5),d0
        beq.s   nofree
        move.l  d0,a1
        moveq   #LOCKSIZE,d0
        jsr     -210(a6)                    ; FreeMem
nofree: tst.l   USED(a5)
        beq.s   unused
        bsr.s   memory
unused: bsr.s   reply
        bra.s   next

memory: moveq   #LOCKSIZE,d0
        move.l  #$10001,d1
        jsr     -198(a6)                    ; AllocMem
        move.l  d0,SPARE(a5)
        rts

get:    move.l  a2,a0
        jsr     -384(a6)                    ; WaitPort
        move.l  a2,a0
        jsr     -372(a6)                    ; GetMsg
        tst.l   d0
        beq.s   get
        move.l  d0,a0
        move.l  10(a0),a4
        rts

reply:  move.l  4(a4),a0
        move.l  a2,4(a4)
        move.l  (a4),a1
        jmp     -366(a6)                    ; PutMsg
        align   4
areaend:
        end
