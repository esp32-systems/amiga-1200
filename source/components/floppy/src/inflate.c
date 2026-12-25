// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      inflate.c
//      Purpose :   Inflate, ZIP and gzip files.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from RFC 1951 (deflate), RFC 1952 (gzip) and PKWARE's note on ZIP files. Checksums aren't looked at : what is
//      damaged nearly always shows in the packing.
//

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "archive_module.h"

typedef struct {
    const uint8_t *in,*end;
    uint32_t bits;                                                                  // Waiting, the next lowest
    int count;
    bool isBad;
} READER;

typedef struct { uint16_t count[16],symbol[288]; } CODE;                            // How many of each length, and what they are

static uint32_t _Bits(READER *r,int n) {
    while (r->count < n) {
        if (r->in >= r->end) { r->isBad = true;return 0; }
        r->bits |= (uint32_t)*r->in++ << r->count;r->count += 8;
    }
    const uint32_t v = r->bits & ((1u << n) - 1);
    r->bits >>= n;r->count -= n;
    return v;
}

static void _MakeCode(CODE *c,const uint8_t *lengths,int n) {
    uint16_t first[16];
    memset(c->count,0,sizeof(c->count));
    for (int i = 0;i < n;i++) c->count[lengths[i]]++;
    c->count[0] = 0;
    first[1] = 0;
    for (int i = 1;i < 15;i++) first[i + 1] = first[i] + c->count[i];
    for (int i = 0;i < n;i++) if (lengths[i] != 0) c->symbol[first[lengths[i]]++] = i;
}

//
//      The next symbol. Codes of a length are in order, and follow on from those one shorter, doubled.
//
static int _Symbol(READER *r,const CODE *c) {
    int code = 0,first = 0,index = 0;
    for (int length = 1;length < 16;length++) {
        if (r->count == 0) {
            if (r->in >= r->end) { r->isBad = true;return -1; }
            r->bits = *r->in++;r->count = 8;
        }
        code |= r->bits & 1;r->bits >>= 1;r->count--;
        const int count = c->count[length];
        if (code - count < first) return c->symbol[index + code - first];
        index += count;first = (first + count) << 1;code <<= 1;
    }
    r->isBad = true;
    return -1;
}

int ARCInflate(const uint8_t *in,uint32_t inSize,uint8_t *out,uint32_t outSize) {
    static const uint16_t lengthBase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const uint8_t lengthExtra[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const uint16_t distanceBase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const uint8_t order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    READER r = { in,in + inSize,0,0,false };
    static CODE literals,distances;
    uint8_t lengths[320];
    uint32_t at = 0;
    bool isLast = false;
    while (!isLast && !r.isBad) {
        isLast = _Bits(&r,1);
        const int kind = _Bits(&r,2);
        if (kind == 0) {                                                            // Not packed
            r.count = 0;r.bits = 0;
            if (r.end - r.in < 4) return -1;
            const uint32_t n = r.in[0] | (r.in[1] << 8);
            r.in += 4;
            if ((uint32_t)(r.end - r.in) < n || outSize - at < n) return -1;
            memcpy(out + at,r.in,n);r.in += n;at += n;
            continue;
        }
        if (kind == 3) return -1;
        if (kind == 1) {                                                            // The usual codes
            for (int i = 0;i < 288;i++) lengths[i] = (i < 144) ? 8 : (i < 256) ? 9 : (i < 280) ? 7 : 8;
            _MakeCode(&literals,lengths,288);
            memset(lengths,5,30);
            _MakeCode(&distances,lengths,30);
        } else {                                                                    // Its own, packed too
            const int nl = _Bits(&r,5) + 257,nd = _Bits(&r,5) + 1,nc = _Bits(&r,4) + 4;
            memset(lengths,0,19);
            for (int i = 0;i < nc;i++) lengths[order[i]] = _Bits(&r,3);
            _MakeCode(&literals,lengths,19);
            for (int i = 0;i < nl + nd && !r.isBad;) {
                const int s = _Symbol(&r,&literals);
                if (s < 0) return -1;
                if (s < 16) { lengths[i++] = s;continue; }
                if (s == 16 && i == 0) return -1;
                const int value = (s == 16) ? lengths[i - 1] : 0;
                int n = (s == 16) ? 3 + _Bits(&r,2) : (s == 17) ? 3 + _Bits(&r,3) : 11 + _Bits(&r,7);
                if (i + n > nl + nd) return -1;
                while (n-- > 0) lengths[i++] = value;
            }
            if (nl > 288) return -1;
            uint8_t both[32];
            memset(both,0,sizeof(both));
            memcpy(both,lengths + nl,nd);
            _MakeCode(&literals,lengths,nl);_MakeCode(&distances,both,30);
        }
        while (!r.isBad) {
            const int s = _Symbol(&r,&literals);
            if (s < 0) return -1;
            if (s < 256) { if (at >= outSize) return -1;out[at++] = s;continue; }
            if (s == 256) break;
            if (s > 285) return -1;
            int n = lengthBase[s - 257] + _Bits(&r,lengthExtra[s - 257]);
            const int d = _Symbol(&r,&distances);
            if (d < 0 || d > 29) return -1;
            const uint32_t back = distanceBase[d] + _Bits(&r,(d < 4) ? 0 : d / 2 - 1);
            if (back > at || outSize - at < (uint32_t)n) return -1;
            while (n-- > 0) { out[at] = out[at - back];at++; }
        }
    }
    return r.isBad ? -1 : (int)at;
}

static uint32_t _Get(const uint8_t *p,int n) { uint32_t v = 0;while (n-- > 0) v = (v << 8) | p[n];return v; }

uint8_t *ARCUnzip(const uint8_t *gz,uint32_t size,uint32_t *outSize) {
    if (size < 20 || gz[0] != 0x1F || gz[1] != 0x8B || gz[2] != 8) return NULL;
    const int flags = gz[3];
    uint32_t at = 10;
    if (flags & 4) at += 2 + _Get(gz + 10,2);
    for (int i = 8;i <= 16;i <<= 1) if (flags & i) { while (at < size && gz[at] != 0) at++;at++; } // Its name, and a comment
    if (flags & 2) at += 2;
    if (at + 8 > size) return NULL;
    *outSize = _Get(gz + size - 4,4);
    if (*outSize == 0 || *outSize > 0x4000000) return NULL;
    uint8_t *out = malloc(*outSize);
    if (out != NULL && ARCInflate(gz + at,size - at - 8,out,*outSize) != (int)*outSize) { free(out);out = NULL; }
    return out;
}

/**
 * @brief      Look through the list at a ZIP's end. (What is before each file can lack its size.)
 */
bool ARCFind(const uint8_t *zip,uint32_t size,int n,bool (*wanted)(const char *name,uint32_t size),ARCENTRY *e) {
    if (size < 22) return false;
    uint32_t end = size - 22;
    while (_Get(zip + end,4) != 0x06054B50) if (end-- == 0 || size - end > 0x10016) return false;
    int count = _Get(zip + end + 10,2);
    uint32_t at = _Get(zip + end + 16,4);
    for (;count > 0;count--) {
        if (at + 46 > size || _Get(zip + at,4) != 0x02014B50) return false;
        const uint8_t *p = zip + at;
        const uint32_t nameSize = _Get(p + 28,2);
        if (at + 46 + nameSize > size) return false;
        const uint32_t keep = (nameSize < sizeof(e->name)) ? nameSize : sizeof(e->name) - 1;
        memcpy(e->name,p + 46 + nameSize - keep,keep);e->name[keep] = '\0';         // (The end of a long one)
        e->method = _Get(p + 10,2);e->packed = _Get(p + 20,4);e->size = _Get(p + 24,4);e->offset = _Get(p + 42,4);
        at += 46 + nameSize + _Get(p + 30,2) + _Get(p + 32,2);
        if (wanted(e->name,e->size) && n-- == 0) return true;
    }
    return false;
}

uint8_t *ARCExtract(const uint8_t *zip,uint32_t size,const ARCENTRY *e) {
    if (e->offset + 30 > size || _Get(zip + e->offset,4) != 0x04034B50 || e->size > 0x10000000) return NULL;
    const uint32_t at = e->offset + 30 + _Get(zip + e->offset + 26,2) + _Get(zip + e->offset + 28,2);
    if (at > size || e->packed > size - at) return NULL;
    uint8_t *out = malloc(e->size + 1);
    if (out == NULL) return NULL;
    if (e->method == 0 && e->packed == e->size) { memcpy(out,zip + at,e->size);return out; }
    if (e->method == 8 && ARCInflate(zip + at,e->packed,out,e->size) == (int)e->size) return out;
    free(out);
    return NULL;
}
