// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_slow.S
//      Purpose :   Calls to C which keep every register, for the 68020's handlers (the board).
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      In : t2 and t3, the arguments. The return address is in t0. Out : t2, the result. Only t0 and t1 are changed : the
//      call itself uses t1, if it is a long way.
//
#if defined(__riscv) && !defined(RUNTIME)
        .section .iram1.cpuslow,"ax"

        .macro  keep name
        .global \name\()_keep
        .type   \name\()_keep,@function
\name\()_keep:
        addi    sp,sp,-64
        sw      ra,0(sp)
        sw      t0,4(sp)
        sw      a0,12(sp)
        sw      a1,16(sp)
        sw      a2,20(sp)
        sw      a3,24(sp)
        sw      a4,28(sp)
        sw      a5,32(sp)
        sw      a6,36(sp)
        sw      a7,40(sp)
        sw      t3,44(sp)
        sw      t4,48(sp)
        sw      t5,52(sp)
        sw      t6,56(sp)
        mv      a0,t2
        mv      a1,t3
        call    \name
        mv      t2,a0
        lw      ra,0(sp)
        lw      t0,4(sp)
        lw      a0,12(sp)
        lw      a1,16(sp)
        lw      a2,20(sp)
        lw      a3,24(sp)
        lw      a4,28(sp)
        lw      a5,32(sp)
        lw      a6,36(sp)
        lw      a7,40(sp)
        lw      t3,44(sp)
        lw      t4,48(sp)
        lw      t5,52(sp)
        lw      t6,56(sp)
        addi    sp,sp,64
        jr      t0
        .endm

        keep    cpuRead8
        keep    cpuRead16
        keep    cpuRead32
        keep    cpuWrite8
        keep    cpuWrite16
        keep    cpuWrite32
        keep    cpuFar
        keep    cpuFullIndex
#endif
