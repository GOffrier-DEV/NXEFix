// Original Xbox games: name, title id and picture out of a default.xbe. Included by packages.cpp. Everything in the file is little endian.
// Headers are loaded as they are in the file, at the base address: an address minus that is a place in the file.
static DWORD L32(const BYTE* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((DWORD)p[3] << 24); }
static int ReadXbe(const char* path, Xex& x)
{
    memset(&x, 0, sizeof(x));
    x.file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (x.file == INVALID_HANDLE_VALUE) return false;
    BYTE h[0x124];
    if (!ReadAt(x.file, 0, h, sizeof(h)) || memcmp(h, "XBEH", 4)) return false;
    const DWORD base = L32(h + 0x104), size = L32(h + 0x108), about = L32(h + 0x118) - base, count = L32(h + 0x11C), table = L32(h + 0x120) - base;
    if (size < sizeof(h) || size > 0x20000 || about > size - 0x60 || count > 256 || table > size || count * 56 > size - table) return false;
    x.hdr = malloc(size + 16);              // zeros behind it
    if (!x.hdr || !ReadAt(x.file, 0, x.hdr, size)) return false;
    x.titleId = L32(x.hdr + about + 8);
    x.disc = ORIGINAL;
    for (DWORD i = 0; i < count; i++) {     // the title's picture, or else the one for saved games
        const BYTE* s = x.hdr + table + i * 56;
        const DWORD name = L32(s + 20) - base;
        if (name >= size) continue;
        const bool title = !memcmp(x.hdr + name, "$$XTIMAGE", 10);
        if (title || (!x.resSize && !memcmp(x.hdr + name, "$$XSIMAGE", 10))) { x.resVa = L32(s + 12); x.resSize = L32(s + 16); }
    }
    return x.titleId != 0;
}

struct Texture { const BYTE* in; DWORD format, width, height; };
static DWORD Rgb(DWORD c) { DWORD r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31; return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | b << 3 | b >> 2; }
static DWORD Mix(DWORD a, DWORD b, DWORD wa, DWORD wb)
{
    DWORD v = 0;
    for (int s = 0; s < 24; s += 8) v |= ((a >> s & 255) * wa + (b >> s & 255) * wb) / (wa + wb) << s;
    return v;
}
static DWORD Texel(const Texture& t, DWORD x, DWORD y)
{
    if (t.format == 0x0C || t.format == 0x0E || t.format == 0x0F) {     // DXT1, 3, 5
        const DWORD size = t.format == 0x0C ? 8 : 16;
        const BYTE* b = t.in + (y / 4 * (t.width / 4) + x / 4) * size + size - 8;
        const DWORD c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8, pick = L32(b + 4) >> 2 * ((y & 3) * 4 + (x & 3)) & 3;
        if (pick < 2) return Rgb(pick ? c1 : c0);
        if (c0 > c1 || size == 16) return pick == 2 ? Mix(Rgb(c0), Rgb(c1), 2, 1) : Mix(Rgb(c0), Rgb(c1), 1, 2);
        return pick == 2 ? Mix(Rgb(c0), Rgb(c1), 1, 1) : 0;
    }
    DWORD at = y * t.width + x;
    if (t.format <= 0x07) {                 // swizzled: the bits of x and y take turns while both have some
        at = 0;
        for (DWORD bit = 1, place = 1; bit < t.width || bit < t.height; bit <<= 1) {
            if (bit < t.width) { if (x & bit) at |= place; place <<= 1; }
            if (bit < t.height) { if (y & bit) at |= place; place <<= 1; }
        }
    }
    if (t.format == 0x05 || t.format == 0x11) return Rgb(t.in[at * 2] | t.in[at * 2 + 1] << 8);
    return L32(t.in + at * 4) & 0xFFFFFF;
}
static BYTE* PngPart(BYTE* p, const char* name, DWORD size)             // its data is in place already
{
    P32(p, size);
    memcpy(p + 4, name, 4);
    DWORD c = 0xFFFFFFFF;
    for (DWORD i = 4; i < size + 8; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0);
    }
    P32(p + 8 + size, ~c);
    return p + 12 + size;
}
// 64 x 64 as the pictures of 360 games. Not compressed: 12.4 KB
#define SIDE 64
#define RAW  (SIDE * (1 + SIDE * 3))
static DWORD WritePng(const Texture& t, BYTE* out)
{
    static const BYTE kStart[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    memcpy(out, kStart, 8);
    BYTE* p = out + 8;
    memset(p + 8, 0, 13);
    p[11] = p[15] = SIDE;
    p[16] = 8;
    p[17] = 2;                              // RGB
    p = PngPart(p, "IHDR", 13);
    BYTE* d = p + 8;
    *d++ = 0x78; *d++ = 0x01;               // zlib, one stored block
    *d++ = 1; *d++ = (BYTE)RAW; *d++ = (BYTE)(RAW >> 8); *d++ = (BYTE)~RAW; *d++ = (BYTE)(~RAW >> 8);
    const DWORD w = t.width > SIDE ? t.width / SIDE : 1, h = t.height > SIDE ? t.height / SIDE : 1;
    const BYTE* raw = d;
    for (DWORD y = 0; y < SIDE; y++) {
        *d++ = 0;
        for (DWORD x = 0; x < SIDE; x++) {
            DWORD sum[3] = { w * h / 2, w * h / 2, w * h / 2 };
            for (DWORD k = 0; k < w * h; k++) {
                const DWORD v = Texel(t, x * t.width / SIDE + k % w, y * t.height / SIDE + k / w);
                sum[0] += v >> 16; sum[1] += v >> 8 & 255; sum[2] += v & 255;
            }
            for (int k = 0; k < 3; k++) *d++ = (BYTE)(sum[k] / (w * h));
        }
    }
    DWORD a = 1, b = 0;
    for (; raw < d; raw++) { a = (a + *raw) % 65521; b = (b + a) % 65521; }
    P32(d, b << 16 | a);
    p = PngPart(p, "IDAT", (DWORD)(d + 4 - p - 8));
    return (DWORD)(PngPart(p, "IEND", 0) - out);
}
static DWORD XbeIcon(Xex& x, BYTE* out)     // 0: it has none that can be read
{
    if (x.resSize < 32 || x.resSize > 0x50000) return 0;
    BYTE* b = malloc(x.resSize);
    if (!b) { x.failed = true; return 0; }
    DWORD size = 0;
    if (!ReadAt(x.file, x.resVa, b, x.resSize)) x.failed = GetLastError() != ERROR_HANDLE_EOF && GetLastError() != ERROR_SUCCESS;
    else if (!memcmp(b, "\x89PNG", 4)) { if (x.resSize <= THUMB_MAX - 8) memcpy(out, b, size = x.resSize); }
    else if (!memcmp(b, "XPR0", 4)) {
        const DWORD head = L32(b + 8), from = L32(b + 16), word = L32(b + 24);
        Texture t = { b + head + from, word >> 8 & 255, 1u << (word >> 20 & 15), 1u << (word >> 24 & 15) };
        const bool four = t.format == 0x06 || t.format == 0x07 || t.format == 0x12 || t.format == 0x1E, two = t.format == 0x05 || t.format == 0x11;
        const DWORD half = four ? 8 : two ? 4 : t.format == 0x0C ? 1 : t.format == 0x0E || t.format == 0x0F ? 2 : 0;     // bytes for two texels
        if (half && t.width >= 4 && t.height >= 4 && t.width <= 512 && t.height <= 512 && head <= x.resSize && from <= x.resSize - head &&
            t.width * t.height / 2 * half <= x.resSize - head - from) size = WritePng(t, out);
    }
    free(b);
    return size;
}
