// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_operations.h
//      Purpose :   Shifts, BCD, multiply, divide and bit fields, for the handlers.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The sizes are constants where these are used, so each is only what it needs. The BCD is the QL project's.
//

#pragma once

#define INLINE              static inline __attribute__((always_inline))
#define TOP(d,bits)         ((uint32_t)(d) << (32 - (bits)))                        // Moved to the top

// *******************************************************************************************
//
//          Shifts and rotates : d is the value (nothing above it), n the count, 0-63.
//          isOne : it is known to be 1 to 8.
//
// *******************************************************************************************

INLINE uint32_t _LSL(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    uint32_t r = TOP(d,bits);
    c->fv = 0;
    if (!isOne && n == 0) c->fc = 0;
    else if (isOne || n < 32) { c->fc = c->fx = (r >> (32 - n)) & 1;r <<= n; }
    else { c->fc = c->fx = (n == 32) ? (r & 1) : 0;r = 0; }
    c->fn = r;c->fz = r;
    return r >> (32 - bits);
}

INLINE uint32_t _ASL(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    const int32_t top = TOP(d,bits);
    const uint32_t r = _LSL(c,d,n,bits,isOne);
    if (isOne ? (bits != 8 || n < 8) : (n < (uint32_t)bits)) {                      // V : did the top bit ever change ?
        const int32_t t = top >> (31 - n);
        c->fv = (t != 0 && t != -1) ? -1 : 0;
    } else c->fv = (d != 0) ? -1 : 0;
    return r;
}

INLINE uint32_t _LSR(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    uint32_t r = d;
    c->fv = 0;
    if (!isOne && n == 0) c->fc = 0;
    else if (isOne || n < 32) { c->fc = c->fx = (d >> (n - 1)) & 1;r = d >> n; }
    else { c->fc = c->fx = (n == 32) ? (d >> 31) : 0;r = 0; }
    c->fn = TOP(r,bits);c->fz = r;
    return r;
}

INLINE uint32_t _ASR(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    int32_t r = (int32_t)TOP(d,bits) >> (32 - bits);
    c->fv = 0;
    if (!isOne && n == 0) c->fc = 0;
    else {
        if (!isOne && n > 31) { c->fc = c->fx = (r >> 31) & 1;r >>= 31; }
        else { c->fc = c->fx = (r >> (n - 1)) & 1;r >>= n; }
    }
    c->fn = r;c->fz = r;
    return (uint32_t)r & (0xFFFFFFFFu >> (32 - bits));
}

INLINE uint32_t _ROL(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    const uint32_t k = n & (bits - 1);
    uint32_t r = d;
    c->fv = 0;
    if (k != 0) r = ((d << k) | (d >> (bits - k))) & (0xFFFFFFFFu >> (32 - bits));
    c->fc = (!isOne && n == 0) ? 0 : (r & 1);
    c->fn = TOP(r,bits);c->fz = r;
    return r;
}

INLINE uint32_t _ROR(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    const uint32_t k = n & (bits - 1);
    uint32_t r = d;
    c->fv = 0;
    if (k != 0) r = ((d >> k) | (d << (bits - k))) & (0xFFFFFFFFu >> (32 - bits));
    c->fc = (!isOne && n == 0) ? 0 : (r >> (bits - 1));
    c->fn = TOP(r,bits);c->fz = r;
    return r;
}

INLINE uint32_t _ROXL(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    uint32_t r = TOP(d,bits),x = c->fx;
    for (uint32_t k = isOne ? n : n % (bits + 1);k != 0;k--) { const uint32_t out = r >> 31;r = (r << 1) | (x << (32 - bits));x = out; }
    c->fc = c->fx = x;c->fv = 0;c->fn = r;c->fz = r;
    return r >> (32 - bits);
}

INLINE uint32_t _ROXR(CPUSTATE *c,uint32_t d,uint32_t n,int bits,bool isOne) {
    uint32_t r = d,x = c->fx;
    for (uint32_t k = isOne ? n : n % (bits + 1);k != 0;k--) { const uint32_t out = r & 1;r = (r >> 1) | (x << (bits - 1));x = out; }
    c->fc = c->fx = x;c->fv = 0;c->fn = TOP(r,bits);c->fz = r;
    return r;
}

// *******************************************************************************************
//
//                              BCD : bytes, X in and out, Z only cleared
//
// *******************************************************************************************

INLINE uint32_t _BCDFlags(CPUSTATE *c,int result,bool carry,bool overflow) {
    c->fx = c->fc = carry;
    c->fv = overflow ? -1 : 0;
    c->fn = (uint32_t)result << 24;
    c->fz |= result & 0xFF;
    return result & 0xFF;
}

INLINE uint32_t _ABCD(CPUSTATE *c,uint32_t s,uint32_t d) {
    const int units = (s & 0x0F) + (d & 0x0F) + c->fx,binary = s + d + c->fx;
    int result = binary;
    if (units > 9) result += 0x06;
    if (binary > 0x99) result += 0x60;
    return _BCDFlags(c,result,binary > 0x99,!(binary & 0x80) && (result & 0x80));
}

INLINE uint32_t _SBCD(CPUSTATE *c,uint32_t s,uint32_t d) {
    const int units = (int)(d & 0x0F) - (int)(s & 0x0F) - (int)c->fx,binary = (int)d - (int)s - (int)c->fx;
    int result = binary;
    if (units < 0) result -= 0x06;
    if (binary < 0) result -= 0x60;
    return _BCDFlags(c,result,result < 0,(binary & 0x80) && !(result & 0x80));
}

// *******************************************************************************************
//
//      Divide : false if it is by 0. If the answer won't fit, V is set and nothing changes.
//
// *******************************************************************************************

INLINE bool _DIVU(CPUSTATE *c,uint32_t s,uint32_t *dn) {
    if (s == 0) return false;
    const uint32_t q = *dn / s,rem = *dn % s;
    c->fc = 0;
    if (q > 0xFFFF) { c->fv = -1;return true; }
    *dn = (rem << 16) | q;
    c->fv = 0;c->fn = q << 16;c->fz = q;
    return true;
}

INLINE bool _DIVS(CPUSTATE *c,uint32_t s,uint32_t *dn) {
    const int32_t divisor = (int16_t)s,dividend = (int32_t)*dn;
    if (divisor == 0) return false;
    c->fc = 0;
    if (divisor == -1 && *dn == 0x80000000u) { c->fv = -1;return true; }            // (The host can't divide this.)
    const int32_t q = dividend / divisor,rem = dividend % divisor;
    if (q > 32767 || q < -32768) { c->fv = -1;return true; }
    *dn = ((uint32_t)rem << 16) | ((uint32_t)q & 0xFFFF);
    c->fv = 0;c->fn = (uint32_t)q << 16;c->fz = q;
    return true;
}
