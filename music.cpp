// HDD:\Music in the dash's music library, played by xam's own player (background music, Guide controls).
// The folder is attached to xam 17559's media manager as one more USB drive, which gives the dash a folder browser.
// WAV files pass for MP3 (type 4) everywhere in xam, except where the player picks the decoder: there they get
// xam's raw PCM codec with the three methods below replaced.
#include "plugin.h"
#include <ppcintrinsics.h>
#include <string.h>

struct KSTR { USHORT len, max; const char* buf; };
extern "C" {
    void RtlInitAnsiString(KSTR*, const char*);
    LONG ObCreateSymbolicLink(KSTR*, KSTR*);
    DWORD MmQueryAddressProtect(void*);
    void MmSetAddressProtect(void*, DWORD, DWORD);
}

#define FAIL ((int)0x80004005)
#define VT(o, n) ((*(DWORD**)(o))[(n) / 4])                 // method at byte offset n of a xam object
static void AddRef(void* o)  { ((int (*)(void*))VT(o, 4))(o); }
static void Release(void* o) { ((int (*)(void*))VT(o, 8))(o); }

static bool IsWav(const WCHAR* path)
{
    const WCHAR* dot = NULL;
    for (int i = 0; i < 260 && path[i]; i++) if (path[i] == '.') dot = path + i;
    return dot && (dot[1] | 32) == 'w' && (dot[2] | 32) == 'a' && (dot[3] | 32) == 'v' && !dot[4];
}

// ---- xam's file stream ----
static DWORD Read(void* s, void* buf, DWORD size)           // short only at the end of the file
{
    DWORD total = 0;
    while (total < size) {
        DWORD got = 0;
        ((int (*)(void*, void*, DWORD, DWORD*))VT(s, 60))(s, (BYTE*)buf + total, size - total, &got);
        if (!got) break;
        total += got;
    }
    return total;
}
static bool Skip(void* s, int n) { return ((int (*)(void*, int))VT(s, 52))(s, n) >= 0; }
static bool Rewind(void* s)      { return ((int (*)(void*, int))VT(s, 56))(s, 1) >= 0; }

// ---- WAV ----
struct Wav {
    DWORD rate, channels, bits, frame;      // of the file; frame in bytes
    bool isFloat;
    DWORD dataPos, dataSize, left;
};
static DWORD L16(const BYTE* p) { return p[0] | (p[1] << 8); }
static DWORD L32(const BYTE* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((DWORD)p[3] << 24); }

static bool ParseWav(void* s, Wav& w)       // leaves the stream at the first sample
{
    BYTE b[40];
    memset(&w, 0, sizeof(w));
    if (Read(s, b, 12) != 12 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return false;
    DWORD pos = 12;
    for (int chunk = 0; chunk < 64; chunk++) {
        if (Read(s, b, 8) != 8) return false;
        pos += 8;
        DWORD size = L32(b + 4);
        if (!memcmp(b, "data", 4)) {
            if (!w.frame) return false;
            w.dataPos = pos;
            w.dataSize = w.left = size ? size : 0xFFFFFFFF;
            return true;
        }
        if (size > 0x7FFFFFF0 - pos) return false;
        DWORD next = size + (size & 1), used = 0;
        if (!memcmp(b, "fmt ", 4)) {
            if (size < 16) return false;
            used = size < sizeof(b) ? size : sizeof(b);
            if (Read(s, b, used) != used) return false;
            DWORD tag = L16(b);
            if (tag == 0xFFFE && used >= 26) tag = L16(b + 24);
            w.channels = L16(b + 2);
            w.rate = L32(b + 4);
            w.bits = L16(b + 14);
            w.isFloat = tag == 3;
            if (w.isFloat ? w.bits != 32 : tag != 1 || (w.bits != 8 && w.bits != 16 && w.bits != 24 && w.bits != 32)) return false;
            if (!w.channels || w.channels > 8 || w.rate < 4000 || w.rate > 384000) return false;
            w.frame = w.channels * w.bits / 8;
        }
        if (next > used && !Skip(s, next - used)) return false;
        pos += next;
    }
    return false;
}

static int Sample(const Wav& w, const BYTE* p)              // to 16 bits
{
    switch (w.bits) {
        case 8:  return (p[0] - 128) << 8;
        case 16: return (short)L16(p);
        case 24: return (short)L16(p + 1);
    }
    if (!w.isFloat) return (short)L16(p + 2);
    union { DWORD u; float f; } v;
    v.u = L32(p);
    if ((v.u & 0x7F800000) == 0x7F800000) return 0;         // inf, nan
    if (v.f >= 1.0f) return 32767;
    if (v.f <= -1.0f) return -32768;
    return (int)(v.f * 32767.0f);
}

// ---- the codec: xam's PCM codec object (664 bytes) with our state behind it ----
#define PCM_SIZE 664
#define PCM_VT   0x8163AC30
#define OUR_TYPE 0x10000                    // its type in the player's codec cache; not one xam uses
static Wav& Of(void* codec) { return *(Wav*)((BYTE*)codec + PCM_SIZE); }
static DWORD Divider(const Wav& w) { return w.rate > 192000 ? 8 : w.rate > 96000 ? 4 : w.rate > 48000 ? 2 : 1; }

static int SetSource(void* codec, void* stream)
{
    Wav& w = Of(codec);
    w.frame = 0;
    int r = ((int (*)(void*, void*))0x819D1F20)(codec, stream);     // the stock one: takes the stream, clears the format
    if (r < 0) return r;
    if (!ParseWav(stream, w)) { w.frame = 0; LogNotify(0xE7000003, 0, 0); return FAIL; }
    DWORD format[32];
    memset(format, 0, sizeof(format));
    format[0x38 / 4] = w.channels > 1 ? 2 : 1;
    format[0x3C / 4] = w.rate / Divider(w);
    format[0x48 / 4] = 16;
    LogNotify(0xE7000002, w.rate, (w.channels << 16) | w.bits);
    return ((int (*)(void*, void*))0x819D1AD8)(codec, format);
}

static int Decode(void* codec, DWORD room, DWORD* out)
{
    *out = 0;
    Wav& w = Of(codec);
    void* sink = *(void**)((BYTE*)codec + 48);
    void* stream = *(void**)((BYTE*)codec + 52);
    if (!w.frame || !sink || !stream) return FAIL;
    DWORD free = ((DWORD (*)(void*))VT(sink, 84))(sink) - ((DWORD (*)(void*))VT(sink, 88))(sink);
    if (room > free) room = free;
    short* to = (short*)((void* (*)(void*))VT(sink, 76))(sink);
    const DWORD n = w.channels > 1 ? 2 : 1, div = Divider(w), step = w.bits / 8, group = w.frame * div;
    DWORD groups = room / (n * 2), done = 0;
    BYTE buf[4096];                                         // a group is 8 * 32 * 8 bits = 256 bytes at most
    while (groups) {
        DWORD want = sizeof(buf) / group;
        if (want > groups) want = groups;
        want *= group;
        if (want > w.left) want = w.left;
        DWORD got = Read(stream, buf, want);
        w.left = got < want ? 0 : w.left - got;
        DWORD k = got / group;
        if (!k) break;
        const BYTE* p = buf;
        for (DWORD g = 0; g < k; g++) {
            int a = 0, b = 0;
            for (DWORD d = 0; d < div; d++, p += w.frame) {
                int l = Sample(w, p);
                if (n == 1) { a += l; continue; }
                int r = Sample(w, p + step);
                if (w.channels > 2) {                       // front pair, plus the rest at half level on both sides
                    int rest = 0;
                    for (DWORD c = 2; c < w.channels; c++) if (c != 3) rest += Sample(w, p + c * step);
                    l = (l + rest / 4) / 2;
                    r = (r + rest / 4) / 2;
                    if (l > 32767) l = 32767; if (l < -32768) l = -32768;
                    if (r > 32767) r = 32767; if (r < -32768) r = -32768;
                }
                a += l;
                b += r;
            }
            *to++ = (short)(a / (int)div);
            if (n == 2) *to++ = (short)(b / (int)div);
        }
        done += k * n * 2;
        groups -= k;
        if (!w.left) break;
    }
    if (!done) return 0;                                    // end of the song
    *out = done;
    return ((int (*)(void*, DWORD))VT(sink, 72))(sink, done);
}

static int Seek(void* codec, DWORD ms, DWORD* actual)
{
    Wav& w = Of(codec);
    void* stream = *(void**)((BYTE*)codec + 52);
    if (!w.frame || !stream) return FAIL;
    ULONGLONG at = (ULONGLONG)ms * w.rate / 1000 * w.frame;
    if (at > w.dataSize) at = w.dataSize / w.frame * w.frame;
    if (at + w.dataPos > 0x7FFFFFFF || !Rewind(stream) || !Skip(stream, (int)(w.dataPos + (DWORD)at))) return FAIL;
    w.left = w.dataSize - (DWORD)at;
    if (actual) *actual = ms;
    return 0;
}

static void* NewCodec()
{
    static DWORD vt[36];
    if (!vt[0]) {
        for (int i = 35; i >= 0; i--) vt[i] = ((const DWORD*)PCM_VT)[i];
        vt[68 / 4] = (DWORD)SetSource;
        vt[120 / 4] = (DWORD)Decode;
        vt[124 / 4] = (DWORD)Seek;
    }
    BYTE* c = (BYTE*)((void* (*)(DWORD))0x819D1980)(PCM_SIZE + sizeof(Wav));
    if (!c) return NULL;
    memset(c, 0, PCM_SIZE + sizeof(Wav));
    ((void* (*)(void*))0x819D1DD0)(c);
    *(DWORD**)c = vt;
    return c;
}

// ---- hooks ----
static bool g_wav;                          // the song the player is opening is a WAV; one player thread

// sub_81706A38: opens the stream of a library song. The song record is at entry + 4, its path at + 44 in it.
static int OpenHook(BYTE* entry, int type, void** stream, void* format)
{
    g_wav = IsWav((const WCHAR*)(entry + 48));
    return ((int (*)(BYTE*, int, void**, void*))0x81706A38)(entry, type, stream, format);
}

// sub_8170D3C0: the decoder for a type; cache is {codec, type}
static int CodecHook(DWORD* cache, int type, void** out, DWORD* isAac)
{
    bool wav = g_wav && type == 4;
    g_wav = false;
    if (!wav) return ((int (*)(DWORD*, int, void**, DWORD*))0x8170D3C0)(cache, type, out, isAac);
    *isAac = 0;
    *out = (void*)cache[0];
    if (!cache[0] || cache[1] != OUR_TYPE) {
        *out = NewCodec();                  // its one reference goes to the caller
        if (!*out) return FAIL;
        if (cache[0]) Release((void*)cache[0]);
        cache[0] = (DWORD)*out;
        cache[1] = OUR_TYPE;
    }
    AddRef(*out);
    return 0;
}

// sub_818628D8: media type from a file name's extension; 0 unknown. what: 1 audio
static int TypeHook(const WCHAR* name, int what)
{
    int type = ((int (*)(const WCHAR*, int))0x818628D8)(name, what);
    return !type && what == 1 && IsWav(name) ? 4 : type;
}

// sub_8187F4F8: fills a song record from the file
static int TagHook(void* reader, const char* device, const WCHAR* path, BYTE* song)
{
    if (!IsWav(path)) return ((int (*)(void*, const char*, const WCHAR*, BYTE*))0x8187F4F8)(reader, device, path, song);
    const WCHAR* name = path;
    for (const WCHAR* p = path; *p; p++) if (*p == '\\') name = p + 1;
    int n = 0;
    while (name[n]) n++;
    n -= 4;                                 // .wav
    if (n > 39) n = 39;
    WCHAR* title = (WCHAR*)(song + 572);
    for (int i = 0; i < n; i++) title[i] = name[i];
    title[n] = 0;
    for (int at = 652; at <= 892; at += 80) *(WCHAR*)(song + at) = 0;       // artist, album, album artist, genre
    DWORD ms = 0;
    void* stream = NULL;
    if (((int (*)(void*, const char*, const WCHAR*, int, void**))0x8187F310)(reader, device, path, 4, &stream) >= 0 && stream) {
        Wav w;
        if (ParseWav(stream, w) && w.dataSize != 0xFFFFFFFF) ms = (DWORD)((ULONGLONG)w.dataSize * 1000 / (w.rate * w.frame));
        Release(stream);
    }
    *(DWORD*)(song + 972) = 0;              // track
    *(DWORD*)(song + 976) = ms;
    *(DWORD*)(song + 980) = 4;
    return 0;
}

// ---- installing ----
// xam is out of reach of a branch from here: each hook gets a jump in the unused end of xam's last code page.
#define STUBS 0x81A7F000
struct Hook { DWORD at, original; void* to; };
static const Hook kHooks[] = {
    { 0x81707864, 0x4BFFF1D5, (void*)OpenHook },
    { 0x81707890, 0x48005B31, (void*)CodecHook },
    { 0x8187F57C, 0x4BFE335D, (void*)TypeHook },
    { 0x8187FA48, 0x4BFE2E91, (void*)TypeHook },
    { 0x8187A810, 0x48004CE9, (void*)TagHook },
    { 0x8187FB58, 0x4BFFF9A1, (void*)TagHook },
};
#define HOOKS (sizeof(kHooks) / sizeof(kHooks[0]))

static __declspec(naked) void InvalidateLine(void*)
{
    __asm {
        icbi r0, r3
        blr
    }
}
static void Put(DWORD at, DWORD value)
{
    void* p = (void*)at;
    DWORD protect = MmQueryAddressProtect(p);
    MmSetAddressProtect(p, 4, PAGE_READWRITE);
    *(volatile DWORD*)p = value;
    __dcbst(0, p);
    __sync();
    InvalidateLine(p);
    __sync();
    __emit(0x4C00012C);                     // isync
    if (protect) MmSetAddressProtect(p, 4, protect);
}
static bool Install()
{
    int i;
    for (i = 0; i < HOOKS; i++) if (*(DWORD*)kHooks[i].at != kHooks[i].original) return false;
    for (i = 0; i < HOOKS * 4; i++) if (((DWORD*)STUBS)[i]) return false;
    for (i = 0; i < HOOKS; i++) {
        DWORD s = STUBS + i * 16, to = (DWORD)kHooks[i].to;
        Put(s, 0x3D600000 | (to >> 16));            // lis r11, to@h
        Put(s + 4, 0x616B0000 | (to & 0xFFFF));     // ori r11, r11, to@l
        Put(s + 8, 0x7D6903A6);                     // mtctr r11
        Put(s + 12, 0x4E800420);                    // bctr
    }
    for (i = 0; i < HOOKS; i++) Put(kHooks[i].at, 0x48000001 | ((STUBS + i * 16 - kHooks[i].at) & 0x03FFFFFC));
    return true;
}

#define MEDIA 0x81AE49F8                    // xam's media manager; three USB slots
#define DRIVE "\\System??\\Pm:"             // all that fits: a slot has room for 14 characters with the final backslash
// From a system thread: a link made by one of the dash's threads goes away with the dash.
void MusicLink()
{
    KSTR link, target;
    RtlInitAnsiString(&link, DRIVE);
    RtlInitAnsiString(&target, "\\Device\\Harddisk0\\Partition1\\Music");
    LogNotify(0xE7000004, ObCreateSymbolicLink(&link, &target), 0);
}

// Runs once per power-on, on a worker thread (file I/O). xam also takes the drive when the folder doesn't exist yet.
void MusicStart()
{
    static const DWORD kSlots[] = { MEDIA + 32416, MEDIA + 32908, MEDIA + 33400 };
    int i;
    for (i = 0; i < 3; i++) if (*(DWORD*)kSlots[i] != 0x816196D0) { LogNotify(0xE7000000, 1, i); return; }
    if (!Install()) { LogNotify(0xE7000000, 2, 0); return; }
    int r = ((int (*)(DWORD, const char*, int))0x818625A0)(MEDIA, DRIVE, 0);
    for (i = 0; i < 3; i++)
        if (!strcmp((const char*)kSlots[i] + 469, DRIVE "\\")) {
            ((int (*)(DWORD, const WCHAR*))0x8187EB10)(kSlots[i], L"Music");
            break;
        }
    LogNotify(0xE7000001, r, i);            // i == 3: not attached
}
