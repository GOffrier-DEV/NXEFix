// WAV, FLAC and Opus for xam 17559's music player, on USB drives and in HDD:\Music (library.cpp).
// WAV, FLAC and Opus files pass for MP3 (type 4) everywhere in xam, except where the player picks the decoder: there
// they get xam's raw PCM codec with the methods below replaced.
#include "plugin.h"
#include "tags.h"
#include "music.h"
#include "pace.h"
#include <ppcintrinsics.h>
#include <string.h>

struct KSTR { USHORT len, max; const char* buf; };
extern "C" {
    void RtlInitAnsiString(KSTR*, const char*);
    LONG ObCreateSymbolicLink(KSTR*, KSTR*);
    DWORD MmQueryAddressProtect(void*);
    LONG KeSetBasePriorityThread(void*, LONG);
    LONG KeSetPriorityClassThread(void*, BOOL);
    void ObReferenceObject(void*);
    void ObDereferenceObject(void*);
    LONG KeDelayExecutionThread(int, int, LARGE_INTEGER*);
    BOOL MmIsAddressValid(void*);
    void MmSetAddressProtect(void*, DWORD, DWORD);
}

#define FAIL ((int)0x80004005)
#define VT(o, n) ((*(DWORD**)(o))[(n) / 4])                 // method at byte offset n of a xam object
static void AddRef(void* o)  { ((int (*)(void*))VT(o, 4))(o); }
static void Release(void* o) { ((int (*)(void*))VT(o, 8))(o); }

static bool IsOurs(const WCHAR* path)       // .wav .flac .opus
{
    const WCHAR* dot = NULL;
    for (int i = 0; i < 260 && path[i]; i++) if (path[i] == '.') dot = path + i;
    if (!dot) return false;
    static const char* const kExt[] = { ".wav", ".flac", ".opus" };
    for (int e = 0; e < 3; e++) {
        int i = 0;
        while (kExt[e][i] && (dot[i] | 32) == (kExt[e][i] | 32)) i++;
        if (!kExt[e][i] && !dot[i]) return true;
    }
    return false;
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

static int IoRead(void* s, unsigned char* to, int n) { return Read(s, to, n); }
#define FILE_STREAM 0x81619A10             // the one class whose fields we know: +56 size, +64 where its 128 KB buffer starts, +72 position in it
static int IoSeek(void* s, unsigned at)
{
    if (at > 0x7FFFFFFF) return 0;
    const DWORD* f = (const DWORD*)s;
    if (f[0] != FILE_STREAM) return Rewind(s) && (!at || Skip(s, at));
    // from here, not from the start: Rewind reads the buffer anew, and Skip once more
    DWORD pos = f[17] + f[18];
    return (at == pos && !(f[20] & 4)) || Skip(s, (int)(at - pos));     // 4: at the end
}
static void OpenIo(void* s, McIo& io)
{
    io.h = s;
    io.read = IoRead;
    io.seek = IoSeek;
    io.size = 0;
    if (*(DWORD*)s == FILE_STREAM) {
        ULONGLONG size = *(ULONGLONG*)((BYTE*)s + 56);
        if (size <= 0x7FFFFFFF) io.size = (unsigned)size;
    }
}

// ---- samples ----
static DWORD L16(const BYTE* p) { return p[0] | (p[1] << 8); }
static DWORD L32(const BYTE* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((DWORD)p[3] << 24); }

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

// ---- the player thread's priority, see pace.h ----
static Pace g_pace;
static void* g_player;                      // the thread, referenced: MusicPace may touch it after it has ended
static volatile LONG g_paceLock;
static void PaceLock()   { while (InterlockedCompareExchange(&g_paceLock, 1, 0)) Sleep(0); }
static void PaceUnlock() { InterlockedExchange(&g_paceLock, 0); }
static DWORD Ms() { return (DWORD)(__mftb() / 50000); }
// Its class is the system's: base 5, and never above 9 whatever is added. Ordinary title threads have 13: only the title's class gets there.
// One above them, or each rest in Decode would cost another 20 ms, the time a busy one of the same level may keep the processor
static void Raise(void* thread, bool high)
{
    KeSetPriorityClassThread(thread, high);
    KeSetBasePriorityThread(thread, high ? 1 : 0);
}

static __declspec(naked) void* CurrentThread()
{
    __asm {
        lwz r3, 0x100(r13)
        blr
    }
}
// Locked; true: Raise the thread, after unlocking when it is this one. Lowered it may not run again for long, and MusicPace couldn't get the lock
static bool Decide() { return g_player && PaceDecide(g_pace, Ms()); }
static const void* g_paced;                 // the song it counts for
static void PaceSong(const void* song, int bytesPerSecond)      // it starts on this thread; 0: ended
{
    // xam lets go of the song before only when the next one is there already, if one that failed came between them
    void *now = bytesPerSecond ? CurrentThread() : NULL, *old;
    if (now) ObReferenceObject(now);
    PaceLock();
    if (!now && song != g_paced) { PaceUnlock(); return; }
    g_paced = now ? song : NULL;
    old = g_player;
    g_player = now;
    g_pace.high = false;
    if (now) {
        PaceReset(g_pace, Ms(), bytesPerSecond);
        g_pace.lowest = g_pace.full;
        g_pace.raised = 0;
        Decide();                           // yes: nothing is waiting
    }
    PaceUnlock();
    if (now) Raise(now, true);
    if (old) {
        if (old != now) Raise(old, false);
        ObDereferenceObject(old);
    }
}
// Every 10 ms from a thread that always gets to run: the player's own can't raise itself while it is kept waiting
void MusicPace()
{
    if (!g_player || InterlockedCompareExchange(&g_paceLock, 1, 0)) return;
    if (!g_pace.high && Decide()) Raise(g_player, true);
    PaceUnlock();
}

// ---- the codec: xam's PCM codec object (664 bytes) with our state behind it ----
#define PCM_SIZE 664
#define PCM_VT   0x8163AC30
#define OUR_TYPE 0x10000                    // its type in the player's codec cache; not one xam uses
struct Song {
    McIo io;
    Wav w;                                  // w.frame 0: not a WAV
    Mc* mc;                                 // FLAC, Opus
    DWORD rate, channels, div;              // of the source, channels 1 or 2; every div samples become one
    ULONGLONG busy, frames;                 // time spent decoding (50 MHz ticks), frames made
};
static Song& Of(void* codec) { return *(Song*)((BYTE*)codec + PCM_SIZE); }

static void Close(Song& s)
{
    if (s.frames) {
        LogNotify(0xE7000006, g_pace.lowest, g_pace.raised);        // least music that was waiting, times it got urgent
        LogNotify(0xE7000005, (DWORD)(s.busy / 50000), (DWORD)(s.frames * 1000 / (s.rate / s.div)));     // ms of work, ms of music
    }
    PaceSong(&s, 0);                        // also when nothing was played of it: the thread's priority is raised from the start
    s.frames = s.busy = 0;
    mc_close(s.mc);
    s.mc = NULL;
    s.w.frame = 0;
}

static void* Destroy(void* codec, int flags)
{
    Close(Of(codec));
    return ((void* (*)(void*, int))0x819D1E30)(codec, flags);
}

static int DropSource(void* codec)          // also called by the stock Close and SetSource
{
    Close(Of(codec));
    return ((int (*)(void*))0x819D1A70)(codec);
}

static int SetSource(void* codec, void* stream)
{
    Song& s = Of(codec);
    int r = ((int (*)(void*, void*))0x819D1F20)(codec, stream);     // the stock one: takes the stream, clears the format
    if (r < 0) return r;
    OpenIo(stream, s.io);
    if (ParseWav(&s.io, s.w, NULL)) {
        s.rate = s.w.rate;
        s.channels = s.w.channels > 1 ? 2 : 1;
    } else {
        s.w.frame = 0;
        if (!Rewind(stream) || (s.mc = mc_open(&s.io)) == NULL) { LogNotify(0xE7000003, 0, 0); return FAIL; }
        s.rate = mc_rate(s.mc);
        s.channels = 2;
    }
    s.div = s.rate > 192000 ? 8 : s.rate > 96000 ? 4 : s.rate > 48000 ? 2 : 1;
    DWORD format[32];
    memset(format, 0, sizeof(format));
    format[0x38 / 4] = s.channels;
    format[0x3C / 4] = s.rate / s.div;
    format[0x48 / 4] = 16;
    LogNotify(0xE7000002, s.rate, s.mc ? 0 : (s.w.channels << 16) | s.w.bits);
    PaceSong(&s, s.rate / s.div * s.channels * 2);
    return ((int (*)(void*, void*))0x819D1AD8)(codec, format);
}

// WAV: up to n frames of the source as 16 bit, s.channels wide
static DWORD ReadWav(Song& s, short* to, DWORD n)
{
    Wav& w = s.w;
    BYTE buf[2048];
    DWORD done = 0, step = w.bits / 8;
    while (done < n) {
        DWORD want = sizeof(buf) / w.frame;
        if (want > n - done) want = n - done;
        want *= w.frame;
        if (want > w.left) want = w.left;
        DWORD got = Read(s.io.h, buf, want), k = got / w.frame;
        w.left = got < want ? 0 : w.left - got;
        if (!k) break;
        done += k;
        for (const BYTE* p = buf; k; k--, p += w.frame) {
            int l = Sample(w, p);
            if (s.channels == 2) {
                int r = Sample(w, p + step);
                if (w.channels > 2) {                       // front pair, plus the rest at half level on both sides
                    int rest = 0;
                    for (DWORD c = 2; c < w.channels; c++) if (c != 3 || w.channels < 6) rest += Sample(w, p + c * step);
                    l = (l + rest / 4) / 2;
                    r = (r + rest / 4) / 2;
                    if (l > 32767) l = 32767; if (l < -32768) l = -32768;
                    if (r > 32767) r = 32767; if (r < -32768) r = -32768;
                }
                *to++ = (short)l;
                *to++ = (short)r;
            } else *to++ = (short)l;
        }
    }
    return done;
}

static int Decode(void* codec, DWORD room, DWORD* out)
{
    *out = 0;
    Song& s = Of(codec);
    void* sink = *(void**)((BYTE*)codec + 48);
    if ((!s.w.frame && !s.mc) || !sink) return FAIL;
    DWORD space = ((DWORD (*)(void*))VT(sink, 84))(sink) - ((DWORD (*)(void*))VT(sink, 88))(sink);
    if (room > space) room = space;
    short* to = (short*)((void* (*)(void*))VT(sink, 76))(sink);
    const DWORD ch = s.channels, div = s.div;
    const DWORD rate = s.rate / div;
    DWORD left = room / (ch * 2), done = 0, slice = 0;
    ULONGLONG start = __mftb(), from = start;
    PaceLock();
    PaceEnter(g_pace, Ms(), ((volatile int*)sink)[17] + ((volatile int*)sink)[32]);     // made, and given to the sound: the sink is part of xam's renderer (81708E18, 819D0888)
    PaceUnlock();
    short buf[1024];                        // whole groups of div frames
    while (left) {
        DWORD want = 1024 / (ch * div);
        if (want > left) want = left;
        short* at = div == 1 ? to : buf;
        DWORD got = s.mc ? mc_read(s.mc, at, want * div) : ReadWav(s, at, want * div), k = got / div;
        if (div > 1)
            for (DWORD i = 0; i < k * ch; i += ch)
                for (DWORD c = 0; c < ch; c++) {
                    int sum = 0;
                    for (DWORD d = 0; d < div; d++) sum += buf[i * div + d * ch + c];
                    to[i + c] = (short)(sum / (int)div);
                }
        to += k * ch;
        done += k;
        left -= k;
        if (got < want * div) break;

        // what is waiting decides the priority. Raised, a piece of 20 ms takes 16 with the rest after it: enough to catch up, and
        // the others get what decoding leaves of them. At a song's start somebody waits for it: the shortest rest
        slice += k;
        int rest = 0;
        if (slice >= rate / 50) {
            PaceLock();
            PaceMade(g_pace, Ms(), (int)((ULONGLONG)slice * 1000000 / rate));
            const bool change = Decide(), high = g_pace.high;
            if (high) rest = g_pace.filling ? 1 : PaceRest((int)((ULONGLONG)slice * 1000 / rate), (int)((__mftb() - from) / 50000));
            PaceUnlock();
            if (change) Raise(CurrentThread(), high);
            slice = 0;
            from = __mftb();
        }
        if (rest && left) {
            ULONGLONG t = __mftb();
            LARGE_INTEGER ms;
            ms.QuadPart = -10000 * rest;
            KeDelayExecutionThread(0, FALSE, &ms);
            from = __mftb();
            start += from - t;
        }
    }
    s.busy += __mftb() - start;
    s.frames += done;
    PaceLock();
    if (slice) PaceMade(g_pace, Ms(), (int)((ULONGLONG)slice * 1000000 / rate));
    const bool change = Decide(), high = g_pace.high;
    PaceUnlock();
    if (change) Raise(CurrentThread(), high);
    // The end of the song. With nothing in it at all an error: xam would play it again and again without a rest when it repeats, and one that fails only once
    if (!done) return s.frames ? 0 : FAIL;
    *out = done * ch * 2;
    return ((int (*)(void*, DWORD))VT(sink, 72))(sink, *out);
}

static void* NewCodec()
{
    static DWORD vt[36];
    if (!vt[1]) {
        vt[0] = (DWORD)Destroy;
        for (int i = 35; i > 0; i--) vt[i] = ((const DWORD*)PCM_VT)[i];
        vt[68 / 4] = (DWORD)SetSource;
        vt[76 / 4] = (DWORD)DropSource;
        vt[120 / 4] = (DWORD)Decode;
    }
    BYTE* c = (BYTE*)((void* (*)(DWORD))0x819D1980)(PCM_SIZE + sizeof(Song));
    if (!c) return NULL;
    memset(c, 0, PCM_SIZE + sizeof(Song));
    ((void* (*)(void*))0x819D1DD0)(c);
    *(DWORD**)c = vt;
    return c;
}

// ---- hooks ----
static bool g_ours;                         // the song the player is opening is one of ours; one player thread

// sub_81706A38: opens the stream of a library song. The song record is at entry + 4, its path at + 44 in it.
static int OpenHook(BYTE* entry, int type, void** stream, void* format)
{
    g_ours = IsOurs((const WCHAR*)(entry + 48));
    int r = ((int (*)(BYTE*, int, void**, void*))0x81706A38)(entry, type, stream, format);
    if (r < 0) g_ours = false;              // CodecHook isn't called for it, but may be for a song that doesn't come through here
    return r;
}

// sub_8170D3C0: the decoder for a type; cache is {codec, type}
static int CodecHook(DWORD* cache, int type, void** out, DWORD* isAac)
{
    bool ours = g_ours && type == 4;
    g_ours = false;
    if (!ours) return ((int (*)(DWORD*, int, void**, DWORD*))0x8170D3C0)(cache, type, out, isAac);
    *isAac = 0;
    *out = (void*)cache[0];
    if (!cache[0] || cache[1] != OUR_TYPE) {
        *out = NewCodec();                  // its one reference is the cache's, the caller gets another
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
    return !type && what == 1 && IsOurs(name) ? 4 : type;
}

static int SafeTags(void* io, void* t) { return ReadTags((McIo*)io, *(Tags*)t); }
static void PutTags(BYTE* song, Tags& t, const WCHAR* path)
{
    if (!t.title[0]) {                      // the file's name
        const WCHAR *name = path, *dot = NULL;
        for (const WCHAR* p = path; *p; p++) if (*p == '\\') name = p + 1; else if (*p == '.') dot = p;
        for (int i = 0; i < 39 && name + i < dot; i++) t.title[i] = name[i];
    }
    memcpy(song + 572, t.title, 80);
    memcpy(song + 652, t.artist, 80);
    memcpy(song + 732, t.album, 80);
    memcpy(song + 812, t.albumArtist[0] ? t.albumArtist : t.artist, 80);
    memcpy(song + 892, t.genre, 80);
    *(DWORD*)(song + 972) = t.track;
    *(DWORD*)(song + 976) = t.ms;
    *(DWORD*)(song + 980) = 4;
}

// sub_8187F4F8: fills a song record from the file
static int TagHook(void* reader, const char* device, const WCHAR* path, BYTE* song)
{
    if (!IsOurs(path)) return ((int (*)(void*, const char*, const WCHAR*, BYTE*))0x8187F4F8)(reader, device, path, song);
    Tags t;
    void* stream = NULL;
    memset(&t, 0, sizeof(t));
    if (((int (*)(void*, const char*, const WCHAR*, int, void**))0x8187F310)(reader, device, path, 4, &stream) >= 0 && stream) {
        McIo io;
        OpenIo(stream, io);
        Guarded(SafeTags, &io, &t);
        Release(stream);
    }
    PutTags(song, t, path);
    return 0;
}

// ---- installing ----
#define STUBS 0x81A7F000
static const XamHook kHooks[] = {
    { 0x81707864, 0x4BFFF1D5, (void*)OpenHook },
    { 0x81707890, 0x48005B31, (void*)CodecHook },
    { 0x8187F57C, 0x4BFE335D, (void*)TypeHook },
    { 0x8187FA48, 0x4BFE2E91, (void*)TypeHook },
    { 0x8187A810, 0x48004CE9, (void*)TagHook },
    { 0x8187FB58, 0x4BFFF9A1, (void*)TagHook },
    { 0x818704E4, 0x4800E385, (void*)LibrarySavePlaylistSong },
#ifdef DELETE_FILES
    { 0x81700758, 0x481611F1, (void*)LibraryDeleteSong },
    { 0x817007C8, 0x48161199, (void*)LibraryDeleteGroup },
    { 0x81700678, 0x481612A1, (void*)LibraryEditAlbum },
    { 0x817006E8, 0x48161249, (void*)LibraryEditSong },
#endif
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
void XamPut(DWORD at, DWORD value) { Put(at, value); }

// ---- for library.cpp ----
#define FOLDER "\\Device\\Harddisk0\\Partition1\\Music\\"
int MusicType(const WCHAR* name) { return TypeHook(name, 1); }
int MusicInfo(const WCHAR* path, BYTE* song) { return TagHook(NULL, FOLDER, path, song); }

// For a scan: xam's stream has 128 KB read at every opening and every jump, this one 4 KB, and more when it goes straight on
static int FileRead(void* h, unsigned char* to, int n)
{
    TagFile& f = *(TagFile*)h;
    int done = 0;
    while (done < n) {
        DWORD in = f.pos - f.at;
        if (f.pos < f.at || in >= f.have) {
            f.chunk = f.have && f.pos == f.at + f.have ? (f.chunk * 2 < sizeof(f.buf) ? f.chunk * 2 : sizeof(f.buf)) : 4096;
            f.at = f.pos & ~4095;
            f.have = 0;
            if (SetFilePointer(f.h, f.at, NULL, FILE_BEGIN) != f.at || !ReadFile(f.h, f.buf, f.chunk, &f.have, NULL)) { f.have = 0; break; }
            in = f.pos - f.at;
            if (in >= f.have) break;        // the end
        }
        DWORD k = f.have - in < (DWORD)(n - done) ? f.have - in : n - done;
        memcpy(to + done, f.buf + in, k);
        done += k;
        f.pos += k;
    }
    return done;
}
static int FileSeek(void* h, unsigned at) { ((TagFile*)h)->pos = at; return 1; }
DWORD MusicTags(const char* file, const WCHAR* path, TagFile& f, BYTE* song)
{
    if (!IsOurs(path)) { MusicInfo(path, song); return 0; }
    Tags t;
    McIo io = { &f, FileRead, FileSeek, 0 };
    memset(&t, 0, sizeof(t));
    f.pos = f.at = f.have = 0;
    f.h = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f.h != INVALID_HANDLE_VALUE) {
        DWORD size = GetFileSize(f.h, NULL);
        if (size <= 0x7FFFFFFF) io.size = size;
        Guarded(SafeTags, &io, &t);
        CloseHandle(f.h);
    } else t.disc = NOFILE;
    PutTags(song, t, path);
    return t.disc;
}
int MusicOpen(const WCHAR* path, int type, void** stream)
{
    return ((int (*)(void*, const char*, const WCHAR*, int, void**))0x8187F310)(NULL, FOLDER, path, type, stream);
}
void MusicScanLink()
{
    KSTR link, target;
    RtlInitAnsiString(&link, "\\??\\PrsmM:");
    RtlInitAnsiString(&target, "\\Device\\Harddisk0\\Partition1");
    ObCreateSymbolicLink(&link, &target);
    RtlInitAnsiString(&link, "\\System??\\PrsmM:");        // what system threads see
    ObCreateSymbolicLink(&link, &target);
}
bool DashRunning()
{
    const DWORD* p = (const DWORD*)0x92141F40;      // two words of dashftp.cpp's patch: the first alone is a nop, which a game at this address can have
    return MmIsAddressValid((void*)p) && *p == 0x60000000 && MmIsAddressValid((void*)0x9214287C) && *(const DWORD*)0x9214287C == 0x39600003;
}

// Once per power-on
void MusicStart()
{
    bool hooks = XamHooks(kHooks, HOOKS, STUBS);
    LogNotify(0xE7000000, hooks, hooks && LibraryInstall());
}
