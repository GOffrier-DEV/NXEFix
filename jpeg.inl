// JPEG to PNG, for unity.cpp: the site has JPEGs, and xam's Quick Launch shows nothing for those. Baseline only (what the site's gd writes), up to
// 256 x 256; larger than 64 x 64 is made smaller. Whatever isn't as expected ends the reading: no picture
#define SIDE_MOST 256
struct Jpeg {
    const BYTE *p, *end;
    DWORD bits;
    int have, width, height, restart, parts, across, down;      // across, down: samples in a block of blocks, 1 or 2
    bool bad;
    BYTE quant[4][64];
    struct Tree { BYTE count[17], value[256]; } tree[2][4];     // DC, AC
    struct Part { BYTE id, h, v, q, dc, ac; int last; BYTE* plane; int stride; } part[3];
};
static int JpegBit(Jpeg& j)
{
    if (!j.have) {
        if (j.p >= j.end) { j.bad = true; return 0; }
        j.bits = *j.p++;
        if (j.bits == 0xFF) { if (j.p < j.end && !*j.p) j.p++; else { j.p--; j.bits = 0; j.bad = true; } }      // a marker: too few data
        j.have = 8;
    }
    return j.bits >> --j.have & 1;
}
static int JpegValue(Jpeg& j, int n)
{
    int v = 0;
    for (int i = 0; i < n; i++) v = v << 1 | JpegBit(j);
    return n && v < 1 << (n - 1) ? v - (1 << n) + 1 : v;
}
static int JpegSymbol(Jpeg& j, const Jpeg::Tree& t)
{
    int code = 0, first = 0, at = 0;
    for (int n = 1; n <= 16 && !j.bad; n++) {
        code = code << 1 | JpegBit(j);
        if (code - first < t.count[n]) return t.value[(at + code - first) & 255];
        at += t.count[n];
        first = (first + t.count[n]) << 1;
    }
    j.bad = true;
    return 0;
}
static const BYTE kZigzag[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };
static const float kCos[8][8] = {           // [x][u]: cos((2x + 1) u pi / 16) / 2, the first / sqrt 2
    { .35355339f, .49039264f, .46193977f, .41573481f, .35355339f, .27778512f, .19134172f, .09754516f },
    { .35355339f, .41573481f, .19134172f, -.09754516f, -.35355339f, -.49039264f, -.46193977f, -.27778512f },
    { .35355339f, .27778512f, -.19134172f, -.49039264f, -.35355339f, .09754516f, .46193977f, .41573481f },
    { .35355339f, .09754516f, -.46193977f, -.27778512f, .35355339f, .41573481f, -.19134172f, -.49039264f },
    { .35355339f, -.09754516f, -.46193977f, .27778512f, .35355339f, -.41573481f, -.19134172f, .49039264f },
    { .35355339f, -.27778512f, -.19134172f, .49039264f, -.35355339f, -.09754516f, .46193977f, -.41573481f },
    { .35355339f, -.41573481f, .19134172f, .09754516f, -.35355339f, .49039264f, -.46193977f, .27778512f },
    { .35355339f, -.49039264f, .46193977f, -.41573481f, .35355339f, -.27778512f, .19134172f, -.09754516f } };
static BYTE Clip(float v) { return v < 0 ? 0 : v > 255 ? 255 : (BYTE)(int)(v + .5f); }
static void JpegBlock(Jpeg& j, Jpeg::Part& c, BYTE* to)
{
    float in[64], half[64];
    int x, y, u;
    memset(in, 0, sizeof(in));
    int n = JpegSymbol(j, j.tree[0][c.dc]);
    if (n > 11) { j.bad = true; return; }
    c.last += JpegValue(j, n);
    in[0] = (float)(c.last * j.quant[c.q][0]);
    for (int k = 1; k < 64 && !j.bad; k++) {
        const int s = JpegSymbol(j, j.tree[1][c.ac]);
        if (!(s & 15)) { if (s != 0xF0) break; k += 15; continue; }
        k += s >> 4;
        if (k > 63 || (s & 15) > 10) { j.bad = true; return; }
        in[kZigzag[k]] = (float)(JpegValue(j, s & 15) * j.quant[c.q][k]);
    }
    for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) {
        float v = 0;
        for (u = 0; u < 8; u++) v += in[y * 8 + u] * kCos[x][u];
        half[y * 8 + x] = v;
    }
    for (y = 0; y < 8; y++, to += c.stride) for (x = 0; x < 8; x++) {
        float v = 128;
        for (u = 0; u < 8; u++) v += half[u * 8 + x] * kCos[y][u];
        to[x] = Clip(v);
    }
}
static int Two(const BYTE* p) { return p[0] << 8 | p[1]; }
static bool JpegHead(Jpeg& j)               // up to the picture's data
{
    j.p += 2;
    while (j.p + 4 <= j.end) {
        if (*j.p != 0xFF) return false;
        const int mark = j.p[1];
        if (mark == 0xFF) { j.p++; continue; }
        const int size = Two(j.p + 2);
        const BYTE *b = j.p + 4, *e = j.p + 2 + size;
        if (size < 2 || e > j.end) return false;
        j.p = e;
        if (mark == 0xDB) for (; b < e; b += 65) {              // quantization, of one byte
            if (*b > 3 || b + 65 > e) return false;
            memcpy(j.quant[*b], b + 1, 64);
        } else if (mark == 0xC4) while (b < e) {                // Huffman
            const int id = *b & 15, kind = *b >> 4;
            int n = 0;
            if (id > 3 || kind > 1 || b + 17 > e) return false;
            Jpeg::Tree& t = j.tree[kind][id];
            for (int i = 1; i < 17; i++) n += t.count[i] = b[i];
            if (n > 256 || b + 17 + n > e) return false;
            memcpy(t.value, b + 17, n);
            b += 17 + n;
        } else if (mark == 0xC0 || mark == 0xC1) {
            if (size < 11 || b[0] != 8 || j.parts) return false;
            j.height = Two(b + 1);
            j.width = Two(b + 3);
            j.parts = b[5];
            if ((j.parts != 1 && j.parts != 3) || size < 8 + 3 * j.parts || !j.width || !j.height || j.width > SIDE_MOST || j.height > SIDE_MOST) return false;
            for (int i = 0; i < j.parts; i++) {
                Jpeg::Part& c = j.part[i];
                c.id = b[6 + 3 * i];
                c.h = b[7 + 3 * i] >> 4;
                c.v = b[7 + 3 * i] & 15;
                c.q = b[8 + 3 * i];
                if (j.parts == 1) c.h = c.v = 1;
                if (!c.h || !c.v || c.h > 2 || c.v > 2 || c.q > 3) return false;
                if (c.h > j.across) j.across = c.h;
                if (c.v > j.down) j.down = c.v;
            }
        } else if (mark == 0xDD) { if (size < 4) return false; j.restart = Two(b); }
        else if (mark == 0xDA) {
            if (!j.parts || size < 6 + 2 * j.parts || b[0] != j.parts) return false;
            for (int i = 0; i < j.parts; i++) {
                if (b[1 + 2 * i] != j.part[i].id || (b[2 + 2 * i] >> 4) > 3 || (b[2 + 2 * i] & 15) > 3) return false;
                j.part[i].dc = b[2 + 2 * i] >> 4;
                j.part[i].ac = b[2 + 2 * i] & 15;
            }
            return true;
        } else if (mark >= 0xC2 && mark <= 0xCF) return false;  // progressive and others
    }
    return false;
}
static void JpegRgb(const Jpeg& j, int x, int y, int* rgb)
{
    float v[3] = { 0, 128, 128 };
    for (int i = 0; i < j.parts; i++) {
        const Jpeg::Part& c = j.part[i];
        v[i] = c.plane[y * c.v / j.down * c.stride + x * c.h / j.across];
    }
    rgb[0] += Clip(v[0] + 1.402f * (v[2] - 128));
    rgb[1] += Clip(v[0] - .344136f * (v[1] - 128) - .714136f * (v[2] - 128));
    rgb[2] += Clip(v[0] + 1.772f * (v[1] - 128));
}
static BYTE* Four(BYTE* p, DWORD v) { p[0] = (BYTE)(v >> 24); p[1] = (BYTE)(v >> 16); p[2] = (BYTE)(v >> 8); p[3] = (BYTE)v; return p + 4; }
static BYTE* Chunk(BYTE* p, const char* name, DWORD size)       // its data is behind the 8 bytes already
{
    DWORD c = 0xFFFFFFFF;
    Four(p, size);
    memcpy(p + 4, name, 4);
    for (DWORD i = 0; i < size + 4; i++) { c ^= p[4 + i]; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0); }
    return Four(p + 8 + size, ~c);
}
#define PNG_SIDE 64                         // not packed: 12.5 KB
static int JpegToPng(const UnityHost* host, BYTE* icon, int size)           // in place; returns the PNG's size, 0: no picture
{
    Jpeg* j = (Jpeg*)host->alloc(sizeof(Jpeg));
    BYTE* planes = NULL;
    int made = 0, i, x, y;
    if (!j) return 0;
    memset(j, 0, sizeof(*j));
    j->p = icon;
    j->end = icon + size;
    if (JpegHead(*j)) {
        const int wide = (j->width + 8 * j->across - 1) / (8 * j->across), high = (j->height + 8 * j->down - 1) / (8 * j->down);
        DWORD room = 0;
        for (i = 0; i < j->parts; i++) room += wide * j->part[i].h * high * j->part[i].v * 64;
        if ((planes = (BYTE*)host->alloc(room)) != NULL) {
            BYTE* at = planes;
            for (i = 0; i < j->parts; i++) {
                Jpeg::Part& c = j->part[i];
                c.plane = at;
                c.stride = wide * c.h * 8;
                at += c.stride * high * c.v * 8;
            }
            for (int n = 0; n < wide * high && !j->bad; n++) {
                if (j->restart && n && !(n % j->restart)) {
                    j->have = 0;
                    if (j->p + 2 > j->end || j->p[0] != 0xFF || (j->p[1] & 0xF8) != 0xD0) { j->bad = true; break; }
                    j->p += 2;
                    for (i = 0; i < 3; i++) j->part[i].last = 0;
                }
                for (i = 0; i < j->parts; i++) {
                    Jpeg::Part& c = j->part[i];
                    for (y = 0; y < c.v; y++) for (x = 0; x < c.h; x++) JpegBlock(*j, c, c.plane + ((n / wide * c.v + y) * c.stride + n % wide * c.h + x) * 8);
                }
            }
            if (!j->bad) {
                const int w = j->width < PNG_SIDE ? j->width : PNG_SIDE, h = j->height < PNG_SIDE ? j->height : PNG_SIDE;
                const DWORD raw = (3 * w + 1) * h;
                memcpy(icon, "\x89PNG\r\n\x1a\n", 8);
                BYTE* p = icon + 8;
                Four(Four(p + 8, w), h);
                memcpy(p + 16, "\x08\x02\0\0\0", 5);
                p = Chunk(p, "IHDR", 13);
                BYTE* d = p + 8;
                *d++ = 0x78; *d++ = 1; *d++ = 1;                // zlib, one block as it is
                *d++ = (BYTE)raw; *d++ = (BYTE)(raw >> 8); *d++ = (BYTE)~raw; *d++ = (BYTE)(~raw >> 8);
                DWORD a = 1, b = 0;
                BYTE* first = d;
                for (y = 0; y < h; y++) {
                    *d++ = 0;
                    for (x = 0; x < w; x++) {
                        int rgb[3] = { 0, 0, 0 }, n = 0;
                        for (int sy = y * j->height / h; sy < (y + 1) * j->height / h; sy++)
                            for (int sx = x * j->width / w; sx < (x + 1) * j->width / w; sx++, n++) JpegRgb(*j, sx, sy, rgb);
                        for (i = 0; i < 3; i++) *d++ = (BYTE)(rgb[i] / n);
                    }
                }
                for (; first < d; first++) { a = (a + *first) % 65521; b = (b + a) % 65521; }
                d = Four(d, b << 16 | a);
                p = Chunk(p, "IDAT", (DWORD)(d - p - 8));
                made = (int)(Chunk(p, "IEND", 0) - icon);
            }
            host->free(planes);
        }
    }
    host->free(j);
    return made;
}
