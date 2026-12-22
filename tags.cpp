// See tags.h. Reads only headers: artwork and audio are passed over.
#include "tags.h"
#include <string.h>

typedef unsigned char U8;
typedef unsigned int U32;
typedef unsigned __int64 U64;

static U32 L16(const U8* p) { return p[0] | (p[1] << 8); }
static U32 L32(const U8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((U32)p[3] << 24); }
static U32 B24(const U8* p) { return (p[0] << 16) | (p[1] << 8) | p[2]; }

// The file, or the packets of an Ogg stream
struct Src {
    const McIo* io;
    U32 pos;
    bool ogg, last;                         // last: the packet ends with this piece
    U32 left;                               // Ogg: bytes left of the current piece
    U8 seg[255];
    int ns, si;

    U32 Raw(void* b, U32 n) { int g = io->read(io->h, (U8*)b, n); if (g < 0) g = 0; pos += g; return g; }
    bool Go(U32 at)         { if (at > 0x7FFFFFFF || !io->seek(io->h, at)) return false; pos = at; return true; }
    bool Piece()                            // the next piece of the packet: what one page has of it
    {
        while (si >= ns) {
            U8 h[27];
            if (Raw(h, 27) != 27 || memcmp(h, "OggS", 4)) return false;
            ns = h[26];
            si = 0;
            if (Raw(seg, ns) != (U32)ns) return false;
        }
        U8 z;
        do left += z = seg[si++]; while (z == 255 && si < ns);
        last = z != 255;
        return true;
    }
    bool Get(void* b, U32 n)                // b NULL: skip
    {
        while (n) {
            U32 k = n;
            if (ogg) {
                while (!left) if (last || !Piece()) return false;
                if (k > left) k = left;
                left -= k;
            }
            if (b) { if (Raw(b, k) != k) return false; b = (U8*)b + k; }
            else if (!Go(pos + k)) return false;
            n -= k;
        }
        return true;
    }
    bool NextPacket()
    {
        do {
            if (left && !Go(pos + left)) return false;
            left = 0;
            if (last) break;
        } while (Piece());
        last = false;
        return true;
    }
};

// UTF-8, or Latin-1 when it isn't
static void Text(U16* to, const U8* p, int n)
{
    int i = 0, k = 0;
    bool utf = true;
    for (int j = 0; j < n && utf; ) {
        int more = p[j] < 0x80 ? 0 : p[j] >= 0xC2 && p[j] < 0xE0 ? 1 : (p[j] & 0xF0) == 0xE0 ? 2 : (p[j] & 0xF8) == 0xF0 ? 3 : 9;
        if (more == 9) utf = false;
        else for (int m = 1; m <= more && utf; m++) {
            if (j + m < n) { if ((p[j + m] & 0xC0) != 0x80) utf = false; }
            else if (m == 1 && n < 100) utf = false;                    // nothing behind it: "Caf\xE9" in Latin-1
            else { n = j; break; }                                      // cut off in the middle
        }
        j += more + 1;
    }
    while (i < n && k < 39 && p[i]) {
        U32 c = p[i++];
        if (utf && c >= 0x80) {
            int more = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
            c &= 0x3F >> more;
            while (more--) c = (c << 6) | (p[i++] & 63);
            if (c >= 0x10000) c = '?';
        }
        to[k++] = (U16)(c < 32 ? ' ' : c);
    }
    while (k && to[k - 1] == ' ') k--;
    to[k] = 0;
}

static bool Is(const U8* p, int n, const char* key)
{
    for (; n && *key; n--, p++, key++) if ((*p >= 'a' && *p <= 'z' ? *p - 32 : *p) != *key) return false;
    return !n && !*key;
}

static U32 Number(const U8* p, int n)
{
    U32 v = 0;
    for (int i = 0; i < n && i < 4 && p[i] >= '0' && p[i] <= '9'; i++) v = v * 10 + p[i] - '0';
    return v;
}

static void Comments(Src& s, U32 size, Tags& t)     // Vorbis comments, in FLAC and Opus alike
{
    U8 b[240];
    U32 n, count;
    if (size < 8 || !s.Get(b, 4) || (n = L32(b)) > size - 8 || !s.Get(NULL, n) || !s.Get(b, 4)) return;
    count = L32(b);
    size -= 8 + n;
    while (count-- && size >= 4) {
        if (!s.Get(b, 4) || (n = L32(b)) > size - 4) return;
        size -= 4 + n;
        U32 k = n < sizeof(b) ? n : sizeof(b);
        if (!s.Get(b, k) || !s.Get(NULL, n - k)) return;
        const U8* eq = (const U8*)memchr(b, '=', k);
        if (!eq) continue;
        int key = (int)(eq - b), len = (int)k - key - 1;
        U16* to = Is(b, key, "TITLE") ? t.title : Is(b, key, "ARTIST") ? t.artist : Is(b, key, "ALBUM") ? t.album :
            Is(b, key, "ALBUMARTIST") || Is(b, key, "ALBUM ARTIST") ? t.albumArtist : Is(b, key, "GENRE") ? t.genre : NULL;
        if (to) { if (!to[0]) Text(to, eq + 1, len); }
        else if (Is(b, key, "TRACKNUMBER")) t.track = Number(eq + 1, len);
        else if (Is(b, key, "DISCNUMBER")) t.disc = Number(eq + 1, len);
    }
}

static bool FlacTags(Src& s, Tags& t)               // after "fLaC"
{
    bool have = false, texts = false;
    U8 b[34];
    for (int i = 0; i < 128; i++) {
        if (!s.Get(b, 4)) break;
        U32 type = b[0] & 127, size = B24(b + 1), next = s.pos + size;
        bool last = b[0] >> 7 != 0;
        if (type == 0 && size == 34) {
            if (!s.Get(b, 34)) break;
            U32 rate = (b[10] << 12) | (b[11] << 4) | (b[12] >> 4);
            U64 total = ((U64)(b[13] & 15) << 32) | ((U32)b[14] << 24) | B24(b + 15);
            if (rate) t.ms = (U32)(total * 1000 / rate);
            have = rate != 0;
        } else if (type == 4) { Comments(s, size, t); texts = true; }
        if (last || (have && texts) || !s.Go(next)) break;       // behind them: the cover
    }
    return have;
}

static bool OpusTags(Src& s, Tags& t)               // at the first page
{
    U8 b[1024 + 27];
    s.ogg = true;
    if (!s.Get(b, 19) || memcmp(b, "OpusHead", 8)) return false;
    U32 skip = L16(b + 10);
    if (!s.NextPacket()) return false;
    if (s.Get(b, 8) && !memcmp(b, "OpusTags", 8)) Comments(s, 0x7FFFFFFF, t);

    // length: the last page with a position; a page is under 64K
    U32 size = s.io->size, at = size > 66048 ? size - 66048 : 0, keep = 0;
    U64 end = 0;
    if (size && s.Go(at))
        for (;;) {
            U32 got = s.Raw(b + keep, 1024), n = keep + got;
            for (U32 i = 0; i + 27 <= n; i++)
                if (b[i] == 'O' && !memcmp(b + i, "OggS", 4) && L32(b + i + 10) != 0xFFFFFFFF) end = ((U64)L32(b + i + 10) << 32) | L32(b + i + 6);
            if (got < 1024) break;
            keep = 26;
            memmove(b, b + n - keep, keep);
        }
    if (end > skip) t.ms = (U32)((end - skip) / 48);
    return true;
}

static void Info(Src& s, U32 size, Tags& t)         // LIST chunk of a WAV
{
    U8 b[120];
    if (size < 4 || !s.Get(b, 4) || memcmp(b, "INFO", 4)) return;
    size -= 4;
    while (size >= 8) {
        if (!s.Get(b, 8)) return;
        U8 id[4];
        memcpy(id, b, 4);
        U32 n = L32(b + 4), all;
        size -= 8;
        if (n > size) return;
        all = n + (n & 1);
        if (all > size) all = size;
        size -= all;
        U32 k = n < sizeof(b) ? n : sizeof(b);
        if (!s.Get(b, k) || !s.Get(NULL, all - k)) return;
        U16* to = !memcmp(id, "INAM", 4) ? t.title : !memcmp(id, "IART", 4) ? t.artist : !memcmp(id, "IPRD", 4) ? t.album :
            !memcmp(id, "IGNR", 4) ? t.genre : NULL;
        if (to) Text(to, b, k);
        else if (!memcmp(id, "ITRK", 4) || !memcmp(id, "IPRT", 4)) t.track = Number(b, k);
    }
}

static void Id3(Src& s, U32 size, Tags& t)          // ID3 chunk of a WAV: INFO has no field for the album's artist and the disc. 2.3, as the ripper and most write it
{
    U8 b[3 + 120];                                  // Text wants 100 or more to see that it was cut off
    if (size < 10 || !s.Get(b, 10) || memcmp(b, "ID3", 3) || b[3] != 3 || b[5]) return;
    size -= 10;
    while ((!t.albumArtist[0] || !t.disc) && size >= 10 && s.Get(b, 10) && b[0]) {
        U32 n = ((U32)b[4] << 24) | B24(b + 5);
        size -= 10;
        if (n > size) return;
        size -= n;
        U16 disc[40], *to = !memcmp(b, "TPE2", 4) ? t.albumArtist : !memcmp(b, "TPOS", 4) ? disc : NULL;
        U32 k = !to ? 0 : n < sizeof(b) ? n : sizeof(b), i = 0;
        if ((k && !s.Get(b, k)) || !s.Get(NULL, n - k)) return;
        if (!k) continue;
        if (b[0] == 0 || b[0] == 3) Text(to, b + 1, (int)k - 1);
        else {
            if (b[0] == 1 && k > 2 && b[1] == 0xFF) for (; i < 39 && 4 + 2 * i < k; i++) to[i] = (U16)L16(b + 3 + 2 * i);
            to[i] = 0;
        }
        if (to == disc) for (t.disc = i = 0; i < 2 && disc[i] >= '0' && disc[i] <= '9'; i++) t.disc = t.disc * 10 + disc[i] - '0';
    }
}

static bool Chunks(Src& s, Wav& w, Tags* t, bool toData)
{
    U8 b[40];
    for (int i = 0; i < 64; i++) {
        if (s.Raw(b, 8) != 8) return false;
        U32 size = L32(b + 4), start = s.pos;
        if (toData && !memcmp(b, "data", 4)) {
            if (!w.frame) return false;
            w.dataPos = start;
            w.dataSize = w.left = size ? size : 0xFFFFFFFF;
            return true;
        }
        if (size > 0x7FFFFFF0 - start) return false;
        if (toData && !memcmp(b, "fmt ", 4)) {
            U32 n = size < sizeof(b) ? size : sizeof(b);
            if (n < 16 || s.Raw(b, n) != n) return false;
            U32 tag = L16(b);
            if (tag == 0xFFFE && n >= 26) tag = L16(b + 24);
            w.channels = L16(b + 2);
            w.rate = L32(b + 4);
            w.bits = L16(b + 14);
            w.isFloat = tag == 3;
            if (w.isFloat ? w.bits != 32 : tag != 1 || (w.bits != 8 && w.bits != 16 && w.bits != 24 && w.bits != 32)) return false;
            if (!w.channels || w.channels > 8 || w.rate < 4000 || w.rate > 384000) return false;
            w.frame = w.channels * w.bits / 8;
        } else if (t && !memcmp(b, "LIST", 4)) Info(s, size, *t);
        else if (t && (!memcmp(b, "ID3 ", 4) || !memcmp(b, "id3 ", 4))) Id3(s, size, *t);
        if (!s.Go(start + size + (size & 1))) return false;
    }
    return false;
}

bool ParseWav(const McIo* io, Wav& w, Tags* t)
{
    U8 b[12];
    Src s;
    memset(&w, 0, sizeof(w));
    memset(&s, 0, sizeof(s));
    s.io = io;
    return s.Raw(b, 12) == 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4) && Chunks(s, w, t, true);
}

bool ReadTags(const McIo* io, Tags& t)
{
    U8 b[10];
    Src s;
    memset(&t, 0, sizeof(t));
    memset(&s, 0, sizeof(s));
    s.io = io;
    if (s.Raw(b, 10) != 10) return false;
    if (!memcmp(b, "RIFF", 4)) {
        Wav w;
        if (!s.Go(0) || !ParseWav(io, w, &t)) return false;
        U32 n = w.dataSize;
        if (io->size && (n == 0xFFFFFFFF || n > io->size - w.dataPos)) n = io->size - w.dataPos;
        else if (n < 0x7FFFFFF0 - w.dataPos && s.Go(w.dataPos + n + (n & 1))) Chunks(s, w, &t, false);     // tags often follow the audio
        if (n != 0xFFFFFFFF) t.ms = (U32)((U64)n * 1000 / (w.rate * w.frame));
        return true;
    }
    U32 at = 0;
    if (!memcmp(b, "ID3", 3)) {
        at = 10 + (((b[6] & 127) << 21) | ((b[7] & 127) << 14) | ((b[8] & 127) << 7) | (b[9] & 127)) + (b[5] & 16 ? 10 : 0);
        if (!s.Go(at) || s.Raw(b, 4) != 4) return false;
    }
    if (!memcmp(b, "fLaC", 4)) return s.Go(at + 4) && FlacTags(s, t);
    return !memcmp(b, "OggS", 4) && s.Go(at) && OpusTags(s, t);
}
