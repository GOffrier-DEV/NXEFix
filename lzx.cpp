#include "lzx.h"
#include <string.h>
#ifdef _XBOX
#include <ppcintrinsics.h>
#endif

static unsigned int g_extra[51], g_base[51];
static volatile bool g_tab;

static void InitTab()
{
    if (g_tab) {
#ifdef _XBOX
        __lwsync();
#endif
        return;
    }
    int j = 0;
    for (int i = 0; i < 51; i += 2) {
        g_extra[i] = j; if (i + 1 < 51) g_extra[i + 1] = j;
        if (i != 0 && j < 17) j++;
    }
    unsigned int b = 0;
    for (int i = 0; i < 51; i++) { g_base[i] = b; b += 1u << g_extra[i]; }
#ifdef _XBOX
    __lwsync();                             // two threads unpack: the table first, then that it is there
#endif
    g_tab = true;
}

struct Bits {
    const unsigned char* p; const unsigned char* end;
    unsigned int bb; int bl; bool over;
};

static __forceinline void Ensure(Bits& b, int n)
{
    while (b.bl < n) {
        unsigned int w = 0;
        if (b.p + 1 < b.end) w = b.p[0] | (b.p[1] << 8); else b.over = true;
        b.p += 2;
        b.bb |= w << (16 - b.bl);
        b.bl += 16;
    }
}
static __forceinline unsigned int Peek(Bits& b, int n) { return b.bb >> (32 - n); }
static __forceinline void Drop(Bits& b, int n) { b.bb <<= n; b.bl -= n; }
static __forceinline unsigned int Read(Bits& b, int n)
{
    if (n == 0) return 0;
    Ensure(b, n);
    unsigned int v = Peek(b, n); Drop(b, n); return v;
}

// The tables of a block, once in 32 KB or more: small. LzxChunk's own loop is what takes the time, that stays fast
#ifdef _XBOX
#pragma optimize("s", on)
#endif
static __declspec(noinline) unsigned int ReadBits(Bits& b, int n) { return Read(b, n); }

static bool Build(LzxHuff* h, const unsigned char* lens, int n)
{
    unsigned short cnt[17] = {0};
    for (int i = 0; i < 1 << LZX_FAST; i++) h->fast[i] = 0;
    for (int i = 0; i < n; i++) cnt[lens[i]]++;
    cnt[0] = 0;
    unsigned int code = 0; unsigned short off = 0;
    for (int l = 1; l <= 16; l++) {
        h->first[l] = (unsigned short)code; h->count[l] = cnt[l]; h->offs[l] = off;
        code = (code + cnt[l]) << 1; off += cnt[l];
    }
    unsigned short nxt[17];
    for (int l = 1; l <= 16; l++) nxt[l] = h->offs[l];
    for (int i = 0; i < n; i++) {
        int l = lens[i]; if (!l) continue;
        unsigned short idx = nxt[l]++;
        h->sym[idx] = (unsigned short)i;
        if (l <= LZX_FAST) {
            unsigned int c = h->first[l] + (idx - h->offs[l]);
            unsigned int lo = c << (LZX_FAST - l), cntf = 1u << (LZX_FAST - l);
            if (lo + cntf > (1u << LZX_FAST)) return false;
            for (unsigned int k = 0; k < cntf; k++) h->fast[lo + k] = (unsigned short)((i << 4) | l);
        }
    }
    return true;
}

static __forceinline int Decode(Bits& b, const LzxHuff* h)
{
    Ensure(b, 16);
    unsigned int pk = b.bb >> 16;
    unsigned short e = h->fast[pk >> (16 - LZX_FAST)];
    if (e) { Drop(b, e & 15); return e >> 4; }
    for (int l = LZX_FAST + 1; l <= 16; l++) {
        unsigned int code = pk >> (16 - l);
        if (code >= h->first[l] && code - h->first[l] < h->count[l]) {
            Drop(b, l);
            return h->sym[h->offs[l] + code - h->first[l]];
        }
    }
    return -1;
}

static __declspec(noinline) int DecodeLen(Bits& b, const LzxHuff* h) { return Decode(b, h); }
static bool ReadLens(Bits& b, LzxCtx* c, unsigned char* lens, int first, int last)
{
    unsigned char pl[20];
    for (int i = 0; i < 20; i++) pl[i] = (unsigned char)ReadBits(b, 4);
    if (!Build(&c->preT, pl, 20)) return false;
    for (int x = first; x < last; ) {
        int z = DecodeLen(b, &c->preT);
        if (z < 0) return false;
        int y;
        if (z == 17) { y = ReadBits(b, 4) + 4; z = 0; if (x + y > last) y = last - x; while (y--) lens[x++] = 0; }
        else if (z == 18) { y = ReadBits(b, 5) + 20; if (x + y > last) y = last - x; while (y--) lens[x++] = 0; }
        else if (z == 19) {
            y = ReadBits(b, 1) + 4;
            z = DecodeLen(b, &c->preT); if (z < 0) return false;
            if (z > 16) return false;
            z = lens[x] - z; if (z < 0) z += 17;
            if (x + y > last) y = last - x;
            while (y--) lens[x++] = (unsigned char)z;
        } else {
            z = lens[x] - z; if (z < 0) z += 17;
            lens[x++] = (unsigned char)z;
        }
    }
    return true;
}

bool LzxInit(LzxCtx* c, unsigned char* window, unsigned int winSize)
{
    InitTab();
    int bits = 0; while ((1u << bits) < winSize) bits++;
    if ((1u << bits) != winSize || bits < 15 || bits > 21) return false;
    c->win = window; c->winSize = winSize; c->wpos = 0;
    c->slots = bits == 20 ? 42 : bits == 21 ? 50 : bits * 2;
    c->r0 = c->r1 = c->r2 = 1;
    c->blockType = 0; c->blockLeft = 0; c->headerRead = false; c->e8Size = 0;
    for (int i = 0; i < LZX_MAX_MAIN; i++) c->mainLens[i] = 0;
    for (int i = 0; i < LZX_MAX_LEN; i++) c->lenLens[i] = 0;
    for (unsigned int i = 0; i < winSize; i++) window[i] = 0;
    return true;
}

#ifdef _XBOX
#pragma optimize("", on)
#endif
const unsigned char* LzxChunk(LzxCtx* c, const unsigned char* in, unsigned int inLen, unsigned int outLen)
{
    Bits b; b.p = in; b.end = in + inLen; b.bb = 0; b.bl = 0; b.over = false;
    const unsigned int mask = c->winSize - 1;
    unsigned char* win = c->win;
    unsigned int pos = c->wpos, start = pos, todo = outLen;
    if ((start & mask) + outLen > c->winSize) return 0;

    if (!c->headerRead) {
        c->headerRead = true;
        if (ReadBits(b, 1)) { c->e8Size = ReadBits(b, 16) << 16; c->e8Size |= ReadBits(b, 16); }
    }

    while (todo > 0) {
        if (c->blockLeft == 0) {
            if (c->blockType == 3 && c->odd) b.p++;          // uncompressed block: skip the odd pad byte
            int t = ReadBits(b, 3);
            unsigned int hi = ReadBits(b, 16), lo = ReadBits(b, 8);
            c->blockLeft = (hi << 8) | lo; c->odd = (lo & 1) != 0;
            if (t < 1 || t > 3) return 0;
            c->blockType = t;
            if (t == 2) {
                unsigned char al[8];
                for (int i = 0; i < 8; i++) al[i] = (unsigned char)ReadBits(b, 3);
                if (!Build(&c->alnT, al, 8)) return 0;
            }
            if (t == 1 || t == 2) {
                if (!ReadLens(b, c, c->mainLens, 0, 256)) return 0;
                if (!ReadLens(b, c, c->mainLens, 256, 256 + c->slots * 8)) return 0;
                if (!Build(&c->mainT, c->mainLens, 256 + c->slots * 8)) return 0;
                if (!ReadLens(b, c, c->lenLens, 0, 249)) return 0;
                if (!Build(&c->lenT, c->lenLens, 249)) return 0;
            } else {
                // align to the next 16-bit word (1 to 16 bits, never 0); at most 15 are buffered here
                if (!b.bl) b.p += 2;
                b.bl = 0; b.bb = 0;
                if (b.p + 12 > b.end) return 0;
                c->r0 = b.p[0] | (b.p[1] << 8) | (b.p[2] << 16) | ((unsigned int)b.p[3] << 24);
                c->r1 = b.p[4] | (b.p[5] << 8) | (b.p[6] << 16) | ((unsigned int)b.p[7] << 24);
                c->r2 = b.p[8] | (b.p[9] << 8) | (b.p[10] << 16) | ((unsigned int)b.p[11] << 24);
                b.p += 12;
            }
        }

        unsigned int run = (unsigned int)c->blockLeft < todo ? (unsigned int)c->blockLeft : todo;
        if (c->blockType == 3) {
            if (b.p + run > b.end) return 0;
            for (unsigned int i = 0; i < run; i++) win[(pos + i) & mask] = b.p[i];
            b.p += run; pos += run; todo -= run; c->blockLeft -= run;
            continue;
        }

        unsigned int left = run;
        bool aligned = c->blockType == 2;
        while (left > 0) {
            int m = Decode(b, &c->mainT);
            if (m < 0 || b.p > b.end + 4) return 0;
            if (m < 256) { win[pos & mask] = (unsigned char)m; pos++; left--; continue; }
            m -= 256;
            unsigned int len = m & 7;
            unsigned int slot = m >> 3;
            if (len == 7) { int ls = Decode(b, &c->lenT); if (ls < 0) return 0; len += ls; }
            len += 2;
            unsigned int off;
            if (slot == 0) off = c->r0;
            else if (slot == 1) { off = c->r1; c->r1 = c->r0; c->r0 = off; }
            else if (slot == 2) { off = c->r2; c->r2 = c->r0; c->r0 = off; }
            else {
                unsigned int ex = g_extra[slot];
                if (aligned && ex >= 3) {
                    unsigned int v = 0;
                    if (ex > 3) v = Read(b, ex - 3) << 3;
                    int a = Decode(b, &c->alnT); if (a < 0) return 0;
                    off = g_base[slot] - 2 + v + a;
                } else {
                    off = g_base[slot] - 2 + Read(b, ex);
                }
                c->r2 = c->r1; c->r1 = c->r0; c->r0 = off;
            }
            if (off == 0 || off > c->winSize) return 0;
            if (len > left) return 0;
            unsigned int s = pos - off;
            unsigned int dp = pos & mask, sp = s & mask;
            if (dp + len <= c->winSize && sp + len <= c->winSize) {
                unsigned char* d = win + dp; const unsigned char* sr = win + sp;
                if (off >= len && off + len <= c->winSize) memcpy(d, sr, len);     // else they overlap
                else for (unsigned int i = 0; i < len; i++) d[i] = sr[i];
            } else {
                for (unsigned int i = 0; i < len; i++) win[(pos + i) & mask] = win[(s + i) & mask];
            }
            pos += len; left -= len;
        }
        todo -= run; c->blockLeft -= run;
    }
    c->wpos = pos & mask;
    return win + (start & mask);
}

void LzxE8(unsigned char* p, unsigned int len, unsigned int pos, unsigned int size)
{
    if (len <= 10) return;
    for (unsigned int i = 0; i < len - 10; i++) {
        if (p[i] != 0xE8) continue;
        int cur = (int)(pos + i), v = p[i + 1] | (p[i + 2] << 8) | (p[i + 3] << 16) | ((unsigned int)p[i + 4] << 24);
        if (v >= -cur && v < (int)size) {
            v = v >= 0 ? v - cur : v + (int)size;
            p[i + 1] = (unsigned char)v; p[i + 2] = (unsigned char)(v >> 8); p[i + 3] = (unsigned char)(v >> 16); p[i + 4] = (unsigned char)(v >> 24);
        }
        i += 4;
    }
}
