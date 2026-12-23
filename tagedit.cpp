// "Edit Song Info": other texts in the tags of a FLAC or an MP3, inside the room its padding leaves. Works on the start of the file in
// memory; library.cpp reads and writes it. Nothing but the changed texts is lost: other tags and covers move up or down, the audio stays
// where it is.
#include "tagedit.h"
#include <string.h>

typedef unsigned char U8;
typedef unsigned int U32;

static U32 L32(const U8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((U32)p[3] << 24); }
static void PutL32(U8* p, U32 v) { for (int i = 0; i < 4; i++, v >>= 8) p[i] = (U8)v; }
static U32 Big(const U8* p, int n, int bits) { U32 v = 0; while (n--) v = (v << bits) | *p++; return v; }
static void PutBig(U8* p, int n, U32 v) { while (n--) { p[n] = (U8)v; v >>= 8; } }

static const char kKeys[6][13] = { "TITLE", "ARTIST", "ALBUM", "ALBUMARTIST", "GENRE", "ALBUM ARTIST" };
static const char kFrames[] = "TIT2TPE1TALBTPE2TCON";
#define ARTISTS(set, seen) if ((set) & 2 && !((seen) & 8)) (set) |= 8     // without an album artist readers take the performer: the album would go with it

static int KeyOf(const U8* p, U32 n)        // which text a comment is, -1 none
{
    for (int k = 0; k < 6; k++) {
        U32 i = 0;
        while (kKeys[k][i] && i < n && (p[i] >= 'a' && p[i] <= 'z' ? p[i] - 32 : p[i]) == kKeys[k][i]) i++;
        if (!kKeys[k][i] && i < n && p[i] == '=') return k == 5 ? 3 : k;
    }
    return -1;
}

static int Flac(U8* b, U32 n, const U16 (*text)[40], int set, U32* from, U32* to)
{
    U32 at = 4, c = 0, old = 0, size, i;
    for (;; at += 4 + size) {               // the comments, and the first padding behind them
        if (at > n || n - at < 4) return EDIT_MORE;
        size = Big(b + at + 1, 3, 8);
        const int type = b[at] & 127;
        if (type == 4 && !c) { c = at; old = size; }
        if (type == 1 && c) break;
        if (b[at] & 128) return EDIT_NO;
    }
    if (n - at < 4 + 1024) return EDIT_MORE;        // what is added is shorter
    const U32 room = size, end = c + 4 + old;
    if (old < 8 || L32(b + c + 4) > old - 8) return EDIT_NO;
    const U32 counter = c + 8 + L32(b + c + 4);
    U32 count = L32(b + counter), p = counter + 4, q = p;
    int seen = 0;
    for (i = count; i; i--) {
        if (end - p < 4 || (size = L32(b + p)) > end - p - 4) return EDIT_NO;
        const int k = KeyOf(b + p + 4, size);
        if (k >= 0) seen |= 1 << k;
        size += 4;
        if (k >= 0 && set >> k & 1) count--;
        else { memmove(b + q, b + p, size); q += size; }
        p += size;
    }
    if (p != end) return EDIT_NO;
    ARTISTS(set, seen);
    U8 add[5 * (4 + 12 + 39 * 3)], *a = add;
    for (int k = 0; k < 5; k++) {
        if (!(set >> k & 1)) continue;
        U8* start = a;
        a += 4;
        for (i = 0; kKeys[k][i]; i++) *a++ = kKeys[k][i];
        *a++ = '=';
        for (i = 0; i < 39 && text[k][i]; i++) {
            const U32 v = text[k][i];
            if (v >= 0xD800 && v < 0xE000) return EDIT_NO;
            if (v < 0x80) { *a++ = (U8)v; continue; }
            if (v < 0x800) *a++ = (U8)(0xC0 | (v >> 6));
            else { *a++ = (U8)(0xE0 | (v >> 12)); *a++ = (U8)(0x80 | ((v >> 6) & 63)); }
            *a++ = (U8)(0x80 | (v & 63));
        }
        PutL32(start, (U32)(a - start - 4));
        count++;
    }
    const U32 more = (U32)(a - add), now = q + more, padding = at + (now - end);    // where the block of padding begins now
    if (now > end && now - end > room) return EDIT_NO;
    memmove(b + now, b + end, at + 4 - end);
    memcpy(b + q, add, more);
    if (now < end) memset(b + padding + 4, 0, end - now);
    PutL32(b + counter, count);
    PutBig(b + c + 1, 3, now - c - 4);
    PutBig(b + padding + 1, 3, room + end - now);
    *from = c;
    *to = (now > end ? padding : at) + 4;
    return EDIT_DONE;
}

static int Id3(U8* b, U32 n, const U16 (*text)[40], int set, U32* from, U32* to)
{
    const int bits = b[3] == 4 ? 7 : 8;     // of a byte of a frame's size
    if ((b[3] != 3 && b[3] != 4) || b[5] || ((b[6] | b[7] | b[8] | b[9]) & 128)) return EDIT_NO;        // 2.2, or things that need more than this
    const U32 end = 10 + Big(b + 6, 4, 7);
    if (end > n) return EDIT_MORE;
    U32 p = 10, q = 10, i;
    int seen = 0;
    *from = 0;
    while (end - p >= 10 && b[p]) {
        for (i = 0; i < 4; i++) if (!((b[p + i] >= 'A' && b[p + i] <= 'Z') || (b[p + i] >= '0' && b[p + i] <= '9'))) return EDIT_NO;
        if (bits == 7 && ((b[p + 4] | b[p + 5] | b[p + 6] | b[p + 7]) & 128)) return EDIT_NO;
        U32 size = Big(b + p + 4, 4, bits);
        if (size > end - p - 10) return EDIT_NO;
        size += 10;
        int k = 4;
        while (k >= 0 && memcmp(b + p, kFrames + k * 4, 4)) k--;
        if (k >= 0) seen |= 1 << k;
        if (k >= 0 && set >> k & 1) { if (!*from) *from = p; }
        else { memmove(b + q, b + p, size); q += size; }
        p += size;
    }
    for (i = p; i < end; i++) if (b[i]) return EDIT_NO;
    if (!*from) *from = p;
    ARTISTS(set, seen);
    memset(b + q, 0, p - q);
    for (int k = 0; k < 5; k++) {
        if (!(set >> k & 1)) continue;
        U32 length = 0;
        bool wide = false;
        for (; length < 39 && text[k][length]; length++) wide |= text[k][length] >= 0x80;
        const U32 size = wide ? 3 + length * 2 : 1 + length;
        if (end - q < 10 + size) return EDIT_NO;
        memcpy(b + q, kFrames + k * 4, 4);
        PutBig(b + q + 4, 4, bits == 7 ? size >> 7 << 8 | (size & 127) : size);
        b[q + 8] = b[q + 9] = 0;
        q += 10;
        b[q++] = wide;                      // 1: UTF-16 with a mark, 0: Latin-1
        if (wide) { b[q++] = 0xFF; b[q++] = 0xFE; }
        for (i = 0; i < length; i++) {
            b[q++] = (U8)text[k][i];
            if (wide) b[q++] = (U8)(text[k][i] >> 8);
        }
    }
    *to = p > q ? p : q;
    return EDIT_DONE;
}

int EditTags(unsigned char* b, unsigned n, const U16 (*text)[40], int set, unsigned* from, unsigned* to)
{
    if (n < 10) return EDIT_NO;
    return !memcmp(b, "fLaC", 4) ? Flac(b, n, text, set, from, to) : !memcmp(b, "ID3", 3) ? Id3(b, n, text, set, from, to) : EDIT_NO;
}
