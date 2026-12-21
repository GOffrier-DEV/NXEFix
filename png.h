// A small PNG reader for the plugin: stored/fixed/dynamic inflate, all five filters, palette (1-8 bits),
// RGB and RGBA at 8 bits. No interlacing. Statics only: one image at a time, single thread.
#pragma once

static const BYTE* pngP;        // next chunk header
static const BYTE* pngEnd;
static const BYTE* pngCur;      // inside the current IDAT
static DWORD pngLeft;
static DWORD pngBits, pngCount;
static bool pngBad;
static BYTE* pngOut;            // inflated scanlines
static DWORD pngOutLen, pngOutPos;
static DWORD pngW, pngH, pngStride, pngPal[256];
static BYTE pngDepth, pngType;

static DWORD Be32(const BYTE* p) { return ((DWORD)p[0] << 24) | ((DWORD)p[1] << 16) | ((DWORD)p[2] << 8) | p[3]; }

static int PngByte()
{
    while (!pngLeft)
    {
        if (pngP + 12 > pngEnd) return -1;
        const DWORD len = Be32(pngP);
        const DWORD type = Be32(pngP + 4);
        if (type == 0x49454E44) return -1;                         // IEND
        if (type == 0x49444154) { pngCur = pngP + 8; pngLeft = len; }   // IDAT
        pngP += 12 + len;
    }
    pngLeft--;
    return *pngCur++;
}

static DWORD PngGet(int n)
{
    while ((int)pngCount < n)
    {
        int b = PngByte();
        if (b < 0) { pngBad = true; b = 0; }
        pngBits |= (DWORD)b << pngCount;
        pngCount += 8;
    }
    const DWORD v = pngBits & ((1u << n) - 1);
    pngBits >>= n;
    pngCount -= n;
    return v;
}

struct PngHuff { WORD count[16]; WORD sym[320]; };

static void PngBuild(PngHuff* h, const BYTE* len, int n)
{
    WORD offs[16];
    for (int i = 0; i < 16; i++) h->count[i] = 0;
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->count[i];
    for (int i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (WORD)i;
}

static int PngDecode(const PngHuff* h)
{
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++)
    {
        code |= (int)PngGet(1);
        const int c = h->count[l];
        if (code - c < first) return h->sym[index + (code - first)];
        index += c; first += c; first <<= 1; code <<= 1;
    }
    return -1;
}

static const WORD pngLenBase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const BYTE pngLenExtra[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const WORD pngDistBase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const BYTE pngDistExtra[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

static void PngCodes(const PngHuff* lit, const PngHuff* dist)
{
    for (;;)
    {
        int s = PngDecode(lit);
        if (s < 0 || pngBad) { pngBad = true; return; }
        if (s < 256)
        {
            if (pngOutPos >= pngOutLen) { pngBad = true; return; }
            pngOut[pngOutPos++] = (BYTE)s;
        }
        else if (s == 256) return;
        else
        {
            s -= 257;
            if (s >= 29) { pngBad = true; return; }
            const DWORD len = pngLenBase[s] + PngGet(pngLenExtra[s]);
            const int d = PngDecode(dist);
            if (d < 0 || d >= 30) { pngBad = true; return; }
            const DWORD back = pngDistBase[d] + PngGet(pngDistExtra[d]);
            if (back > pngOutPos || pngOutPos + len > pngOutLen) { pngBad = true; return; }
            for (DWORD i = 0; i < len; i++, pngOutPos++) pngOut[pngOutPos] = pngOut[pngOutPos - back];
        }
    }
}

static void PngInflate()
{
    static PngHuff lit, dist;
    BYTE len[320];
    int last;
    PngGet(16);                                                    // zlib header
    do
    {
        last = (int)PngGet(1);
        const int type = (int)PngGet(2);
        if (type == 0)
        {
            pngBits = 0; pngCount = 0;
            const int a = PngByte(), b = PngByte();
            DWORD n = (DWORD)(a | (b << 8));
            PngByte(); PngByte();
            if (a < 0 || b < 0 || pngOutPos + n > pngOutLen) { pngBad = true; return; }
            while (n--) { const int c = PngByte(); if (c < 0) { pngBad = true; return; } pngOut[pngOutPos++] = (BYTE)c; }
        }
        else if (type == 1)
        {
            int i = 0;
            for (; i < 144; i++) len[i] = 8;
            for (; i < 256; i++) len[i] = 9;
            for (; i < 280; i++) len[i] = 7;
            for (; i < 288; i++) len[i] = 8;
            PngBuild(&lit, len, 288);
            for (i = 0; i < 30; i++) len[i] = 5;
            PngBuild(&dist, len, 30);
            PngCodes(&lit, &dist);
        }
        else if (type == 2)
        {
            static const BYTE order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
            const int nlen = (int)PngGet(5) + 257, ndist = (int)PngGet(5) + 1, ncode = (int)PngGet(4) + 4;
            int i;
            if (nlen > 286 || ndist > 30) { pngBad = true; return; }
            for (i = 0; i < 19; i++) len[i] = 0;
            for (i = 0; i < ncode; i++) len[order[i]] = (BYTE)PngGet(3);
            PngBuild(&lit, len, 19);
            for (i = 0; i < nlen + ndist && !pngBad;)
            {
                const int s = PngDecode(&lit);
                if (s < 0) { pngBad = true; return; }
                if (s < 16) len[i++] = (BYTE)s;
                else
                {
                    BYTE v = 0; int rep;
                    if (s == 16) { if (!i) { pngBad = true; return; } v = len[i - 1]; rep = 3 + (int)PngGet(2); }
                    else if (s == 17) rep = 3 + (int)PngGet(3);
                    else rep = 11 + (int)PngGet(7);
                    if (i + rep > nlen + ndist) { pngBad = true; return; }
                    while (rep--) len[i++] = v;
                }
            }
            if (pngBad) return;
            PngBuild(&lit, len, nlen);
            PngBuild(&dist, len + nlen, ndist);
            PngCodes(&lit, &dist);
        }
        else { pngBad = true; return; }
    } while (!last && !pngBad);
}

// Fills pngW/pngH/pngPal and returns the unfiltered scanlines (stride pngStride, one filter byte first), or 0.
// The caller frees the result with its allocator's free; alloc(size) supplies the memory.
static BYTE* PngLoad(const BYTE* file, DWORD size, BYTE* (*alloc)(DWORD))
{
    if (size < 33 || Be32(file) != 0x89504E47) return 0;
    pngEnd = file + size;
    pngW = pngH = 0;
    for (const BYTE* p = file + 8; p + 12 <= pngEnd;)
    {
        const DWORD len = Be32(p), type = Be32(p + 4);
        if (p + 12 + len > pngEnd) break;
        if (type == 0x49484452 && len >= 13)
        {
            pngW = Be32(p + 8); pngH = Be32(p + 12); pngDepth = p[16]; pngType = p[17];
            if (p[20]) return 0;                                   // interlaced
        }
        else if (type == 0x504C5445)
            for (DWORD i = 0; i < len / 3 && i < 256; i++)
                pngPal[i] = 0xFF000000 | ((DWORD)p[8 + i * 3] << 16) | ((DWORD)p[9 + i * 3] << 8) | p[10 + i * 3];
        else if (type == 0x74524E53 && pngType == 3)
            for (DWORD i = 0; i < len && i < 256; i++) pngPal[i] = (pngPal[i] & 0xFFFFFF) | ((DWORD)p[8 + i] << 24);
        p += 12 + len;
    }
    const DWORD channels = pngType == 3 ? 1 : pngType == 2 ? 3 : pngType == 6 ? 4 : 0;
    if (!pngW || !pngH || pngW > 4096 || pngH > 4096 || !channels || (pngType != 3 && pngDepth != 8)) return 0;
    pngStride = 1 + (pngW * channels * pngDepth + 7) / 8;
    pngOutLen = pngStride * pngH;
    pngOut = alloc(pngOutLen);
    if (!pngOut) return 0;
    pngP = file + 8; pngLeft = 0; pngBits = 0; pngCount = 0; pngOutPos = 0; pngBad = false;
    PngInflate();
    if (pngBad || pngOutPos != pngOutLen) return 0;
    const DWORD bpp = pngType == 3 ? 1 : channels;
    for (DWORD y = 0; y < pngH; y++)
    {
        BYTE* row = pngOut + y * pngStride;
        const BYTE* up = y ? row - pngStride + 1 : 0;
        const int f = *row++;
        for (DWORD i = 0; i < pngStride - 1; i++)
        {
            const int a = i >= bpp ? row[i - bpp] : 0, b = up ? up[i] : 0, c = (up && i >= bpp) ? up[i - bpp] : 0;
            int v = row[i];
            if (f == 1) v += a;
            else if (f == 2) v += b;
            else if (f == 3) v += (a + b) >> 1;
            else if (f == 4)
            {
                const int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
                v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
            }
            row[i] = (BYTE)v;
        }
    }
    return pngOut;
}

// ARGB of one pixel of the loaded image.
static DWORD PngPixel(const BYTE* image, DWORD x, DWORD y)
{
    const BYTE* row = image + y * pngStride + 1;
    if (pngType == 3)
    {
        const DWORD per = 8 / pngDepth, shift = (per - 1 - x % per) * pngDepth;
        return pngPal[(row[x / per] >> shift) & ((1u << pngDepth) - 1)];
    }
    if (pngType == 2) return 0xFF000000 | ((DWORD)row[x * 3] << 16) | ((DWORD)row[x * 3 + 1] << 8) | row[x * 3 + 2];
    return ((DWORD)row[x * 4 + 3] << 24) | ((DWORD)row[x * 4] << 16) | ((DWORD)row[x * 4 + 1] << 8) | row[x * 4 + 2];
}
