// HDD:\Music inside the music library's Hard Drive entry.
// Hard Drive is a source object in xam 17559 that answers from a database of ripped music. It gets a method table of
// ours: songs, albums, artists and genres are answered with the stock items and those of an in-memory index of
// HDD:\Music merged, in the stock order. The database is only read. Our songs carry their path where stock ones have
// a type and a record id.
#include "plugin.h"
#include "music.h"
#include "tagedit.h"
#include <ppcintrinsics.h>
#include <string.h>

extern "C" {
    int KeGetCurrentProcessType();
    void* __cdecl malloc(size_t);           // codec/compat.cpp: xam's allocator. On a thread of the title it is the title's memory
    void __cdecl free(void*);
    void* __cdecl realloc(void*, size_t);
    LONG MmQueryStatistics(DWORD* statistics);
    void KeEnterCriticalRegion();           // a game that starts doesn't end this thread before KeLeaveCriticalRegion
    void KeLeaveCriticalRegion();
}
// Pages of the system's pool, for what must still be there in the next title: the index, and the lists of songs that play on.
// spare: free pages that must be left. free() takes these too.
static void* PageAlloc(DWORD size, DWORD spare)
{
    DWORD s[26] = { sizeof(s) };
    if (size > 0x4000000 || MmQueryStatistics(s) < 0 || s[14] < (size + 16 + 4095) / 4096 + spare) return NULL;
    char* p = ((char* (*)(DWORD, DWORD))0x816E69E0)(size + 16, 0xA08C8014);
    if (!p) return NULL;
    *(DWORD*)p = size;                      // as malloc() does
    return p + 16;
}
#define INDEX_SPARE 640                     // the 9199 Guide wants up to 517 in a game (pages/games.inl), its Friends more
#define LIST_SPARE  128
typedef unsigned short U16;

#define SOURCE   0x81AE4A48                 // the Hard Drive object
#define STOCK_VT 0x81618940
#define STOCK(n) (((const DWORD*)STOCK_VT)[(n) / 4])
#define E_ARG    ((int)0x80070057)
#define NONE     0xFFFFFFFF

typedef int (*OpenFn)(void* self, const DWORD* c, DWORD mask, DWORD kind, DWORD sort, DWORD start, DWORD flags,
    DWORD* st, int* opened, int* sorted, int* total);
typedef int (*FillFn)(void* self, DWORD* st, int forward, BYTE* items, DWORD n, DWORD* got);
typedef int (*CloseFn)(void* self, DWORD mask, DWORD* st);

static int Cmp(const U16* a, const U16* b) { return ((int (*)(const U16*, const U16*, int))0x818914C8)(a, b, 39); }     // the database's order
static bool Same(const U16* a, const U16* b) { return !((int (*)(const U16*, const U16*, int))0x8186B520)(a, b, 39); }

// ---- the index ----
#define MOST 25000                          // what the dash's play list holds
enum { ALBUM, ARTIST, GENRE, KINDS };       // item types 3, 4, 5 in xam
typedef DWORD Text;                         // a string of an Index: number of its block * 4096 + where in it. Never 0
struct Group {
    Text name;
    Text artist;                            // albums: the album's artist
    DWORD hash;                             // of the name, see NameHash
    DWORD stock;                            // record id of the same thing in the database, or NONE
    int parent;                             // albums: artist group, -1 none
    int genre;
    DWORD gone;                             // albums: what SongsOf loses with the songs that were deleted here
};
struct Song {
    Text folder, name;                      // UTF-8: "Artist\\Album\\" relative to Music; "file.mp3", 0, the title, 0. A title that is in the
                                            // file's name is INNAME, where in it, how long
    Text performer;
    DWORD stamp, ms;
    U16 track, format;                      // track: TrackOf; format: xam's, and EDITED
    U16 in[KINDS];                          // groups, NOGROUP none
};
#define NOGROUP 0xFFFF
#define EDITED 0x8000                       // other names than in the file's tags: the user's, see Edit
#define CHOSEN 0x4000                       // while Edit is at it
#define INNAME ((char)0xFF)                 // never in UTF-8
// Discs of one album go one after the other: the disc's number less one is in the upper 6 bits of Song::track
static U16 TrackOf(DWORD track, DWORD disc)
{
    if (track > 1023) track = 1023;
    return (U16)(track && disc > 1 && disc < 65 ? ((disc - 1) << 10) | track : track);
}
// A scan makes the index in the dash's memory, where there is plenty. A game ends that, so a copy goes into the system's pages, exactly
// as large as needed. A library that is too big for those stays in the dash's memory: it is there in the dash as always, and not in games.
struct Index {
    volatile LONG refs;
    bool pages;                             // the copy: all but the blocks is in one piece with this
    Song* songs;
    int count, room;
    Group* groups[KINDS];
    int groupCount[KINDS], groupRoom[KINDS];
    bool linked[KINDS];                     // Group::stock is filled in
    BYTE** blocks;                          // strings
    int blockCount, blockRoom;
    DWORD used;                             // of the last block
    DWORD* shared;                          // while it is made: hash and Text of the strings that many songs have
    int sharedCount, sharedRoom;
};
#define BLOCK 0xFF0                         // with PageAlloc's 16 bytes: a page
static Index* volatile g_index;
static volatile LONG g_lock, g_scanning, g_scanAgain;    // again: files came while a scan was on its way, maybe behind it
static volatile DWORD g_scanTick;
static volatile LONG g_tagLock;             // somebody is at UNDO
static volatile bool g_databaseChanged;
volatile bool g_musicDeleted;                // by a thread that can't scan: WatchGames does it within 2 s
static volatile bool g_unsaved;             // Delete changed the index: the next scan saves it
static bool g_kept;                         // g_index is in the system's pages
static volatile DWORD g_dashes;             // counts LibraryReset
static Index* volatile g_held[4];           // references of the title's threads, for LibraryReset: starting a game ends them. The rest goes with its memory
static bool Kept(const void* p) { return (DWORD)p >= 0xA0000000; }

// A title's threads are ended by an APC: not while they have the lock, or the player and the Guide would wait for it in the next title
static void Lock()   { KeEnterCriticalRegion(); while (InterlockedCompareExchange(&g_lock, 1, 0)) Sleep(0); }
static void Unlock() { InterlockedExchange(&g_lock, 0); KeLeaveCriticalRegion(); }
static void Put(Index* x)
{
    if (!x || InterlockedDecrement(&x->refs)) return;
    for (int i = 0; i < x->blockCount; i++) free(x->blocks[i]);
    if (!x->pages) {
        for (int k = 0; k < KINDS; k++) free(x->groups[k]);
        free(x->songs);
        free(x->blocks);
        free(x->shared);
    }
    free(x);
}
static Index* Grab()
{
    Lock();
    Index* x = g_kept || DashRunning() ? g_index : NULL;
    if (x) InterlockedIncrement(&x->refs);
    Unlock();
    return x;
}

// Grab and Put for a function that takes its time
static Index* Hold()
{
    KeEnterCriticalRegion();
    Index* x = Grab();
    if (x && KeGetCurrentProcessType() == 1)
        for (int i = 0; i < 4 && InterlockedCompareExchange((volatile LONG*)&g_held[i], (LONG)x, 0); i++) ;
    KeLeaveCriticalRegion();
    return x;
}
static void Release(Index* x, bool put = true)      // put false: the reference goes on elsewhere; in a critical region
{
    KeEnterCriticalRegion();
    if (x && KeGetCurrentProcessType() == 1)
        for (int i = 0; i < 4 && InterlockedCompareExchange((volatile LONG*)&g_held[i], 0, (LONG)x) != (LONG)x; i++) ;
    if (put) Put(x);
    KeLeaveCriticalRegion();
}

static bool Grow(void** list, int* room, int count, int size)
{
    if (count < *room) return true;
    int n = *room ? *room * 2 : 64;
    void* p = realloc(*list, n * size);
    if (!p) return false;
    *list = p;
    *room = n;
    return true;
}
static const char* Utf8(const Index* x, Text t) { return (const char*)x->blocks[t >> 12] + (t & 0xFFF); }
static const U16* Wide(const Index* x, Text t)  { return (const U16*)Utf8(x, t); }
static void CopyText(void* to, const Index* x, Text t) { lstrcpynW((WCHAR*)to, (const WCHAR*)Wide(x, t), 40); }
static char* Keep(Index* x, DWORD size, int align, Text* t)     // room for a string; NULL: no memory
{
    DWORD at = (x->used + align - 1) & ~(align - 1);
    if (!x->blockCount || at + size > BLOCK) {
        if (!Grow((void**)&x->blocks, &x->blockRoom, x->blockCount, 4)) return NULL;
        BYTE* b = (BYTE*)malloc(BLOCK);
        if (!b) return NULL;
        x->blocks[x->blockCount++] = b;
        at = 2;
    }
    x->used = at + size;
    *t = ((DWORD)(x->blockCount - 1) << 12) | at;
    return (char*)x->blocks[x->blockCount - 1] + at;
}
static Text Share(Index* x, const void* p, DWORD size)      // with its 0; the same one again for the same bytes. 0: no memory
{
    DWORD hash = 0x811C9DC6, i;
    Text t;
    for (i = 0; i < size; i++) hash = (hash ^ ((const BYTE*)p)[i]) * 0x01000193;
    if (x->sharedCount * 2 >= x->sharedRoom) {
        int n = x->sharedRoom ? x->sharedRoom * 2 : 256;
        DWORD* to = (DWORD*)malloc(n * 8);
        if (!to) return 0;
        memset(to, 0, n * 8);
        for (int k = 0; k < x->sharedRoom; k++) {
            const DWORD* e = x->shared + k * 2;
            if (!e[1]) continue;
            for (i = e[0] & (n - 1); to[i * 2 + 1]; ) i = (i + 1) & (n - 1);
            to[i * 2] = e[0];
            to[i * 2 + 1] = e[1];
        }
        free(x->shared);
        x->shared = to;
        x->sharedRoom = n;
    }
    for (i = hash & (x->sharedRoom - 1); (t = x->shared[i * 2 + 1]) != 0; i = (i + 1) & (x->sharedRoom - 1))
        if (x->shared[i * 2] == hash && (t & 0xFFF) + size <= BLOCK && !memcmp(Utf8(x, t), p, size)) return t;
    char* to = Keep(x, size, 2, &t);
    if (!to) return 0;
    memcpy(to, p, size);
    x->shared[i * 2] = hash;
    x->shared[i * 2 + 1] = t;
    x->sharedCount++;
    return t;
}
static Text ShareText(Index* x, const U16* s)
{
    U16 t[40];
    int n = 0;
    while (n < 39 && s[n]) { t[n] = s[n]; n++; }
    t[n] = 0;
    return Share(x, t, (n + 1) * 2);
}
static bool KeepPath(Index* x, Song& s, const char* path, const U16* title)
{
    const char* name = path;
    for (const char* p = path; *p; p++) if (*p == '\\') name = p + 1;
    char folder[300], text[40 * 3], *to = text;
    DWORD n = (DWORD)(name - path), length = (DWORD)strlen(name) + 1;
    memcpy(folder, path, n);
    folder[n] = 0;
    for (int i = 0; i < 39 && title[i]; i++) {
        DWORD c = title[i];
        if (c < 0x80) *to++ = (char)c;
        else {
            if (c < 0x800) *to++ = (char)(0xC0 | (c >> 6));
            else { *to++ = (char)(0xE0 | (c >> 12)); *to++ = (char)(0x80 | ((c >> 6) & 63)); }
            *to++ = (char)(0x80 | (c & 63));
        }
    }
    *to++ = 0;
    const char* in = strstr(name, text);
    if (in && to - text > 4 && in - name < 256) {
        text[2] = (char)(to - text - 1);
        text[1] = (char)(in - name);
        text[0] = INNAME;
        to = text + 3;
    }
    if ((s.folder = Share(x, folder, n + 1)) == 0) return false;
    char* at = Keep(x, length + (DWORD)(to - text), 1, &s.name);
    if (!at) return false;
    memcpy(at, name, length);
    memcpy(at + length, text, to - text);
    return true;
}

static DWORD NameHash(const U16* s, DWORD h = 0x811C9DC6)        // equal for names that are the Same
{
    for (int i = 0; i < 39 && s[i]; i++) h = (h ^ (s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i])) * 0x01000193;
    return h;
}
static int FindGroup(Index* x, int kind, const U16* name, const U16* artist, bool add = true)     // -1: not there, or no memory
{
    if (!name[0]) return -1;
    int i, n = x->groupCount[kind];
    DWORD hash = NameHash(name);
    for (i = n - 1; i >= 0; i--) {
        const Group& g = x->groups[kind][i];
        if (g.hash == hash && Same(Wide(x, g.name), name) && (kind != ALBUM || Same(Wide(x, g.artist), artist))) return i;
    }
    if (!add || !Grow((void**)&x->groups[kind], &x->groupRoom[kind], n, sizeof(Group))) return -1;
    Group& g = x->groups[kind][n];
    memset(&g, 0, sizeof(g));
    g.hash = hash;
    g.name = ShareText(x, name);
    g.artist = kind == ALBUM ? ShareText(x, artist) : g.name;
    g.stock = NONE;
    g.parent = g.genre = -1;
    if (!g.name || !g.artist) return -1;
    x->groupCount[kind]++;
    return n;
}

// ---- scanning ----
static bool ToWide(const char* s, WCHAR* to, int room)      // false: not UTF-8 or too long, xam couldn't open it either
{
    int k = 0;
    while (*s) {
        DWORD c = (BYTE)*s++;
        if (c >= 0x80) {
            int more = c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 0;
            if (!more) return false;
            c &= more == 1 ? 31 : 15;
            while (more--) { if ((*s & 0xC0) != 0x80) return false; c = (c << 6) | (*s++ & 63); }
        }
        if (k >= room - 1) return false;
        to[k++] = (WCHAR)c;
    }
    to[k] = 0;
    return true;
}
static char* PathOf(const Index* x, const Song& s, char* to)    // 300 characters, as in Scan
{
    strcpy(to, Utf8(x, s.folder));
    strcat(to, Utf8(x, s.name));
    return to;
}
static const U16* TitleOf(const Index* x, const Song& s, U16* to)       // 40 characters
{
    const char *name = Utf8(x, s.name), *title = name + strlen(name) + 1;
    char part[40 * 3];
    if (*title == INNAME) {
        memcpy(part, name + (BYTE)title[1], title[2]);
        part[title[2]] = 0;
        title = part;
    }
    ToWide(title, (WCHAR*)to, 40);
    return to;
}
static DWORD PathHash(const char* s)
{
    DWORD h = 0x811C9DC6;
    while (*s) h = (h ^ (BYTE)*s++) * 0x01000193;
    return h;
}
static DWORD StampOf(const WIN32_FIND_DATAA& fd)     // to see that a file changed
{
    return fd.nFileSizeLow ^ (fd.ftLastWriteTime.dwLowDateTime ^ fd.ftLastWriteTime.dwHighDateTime) * 0x01000193;
}

struct Scan {
    Index *x, *old;                         // x NULL: only looks whether old still holds
    Index* edits;                           // the songs with names of the user's
    int* table;                             // old's songs by path hash: index + 1, 0 free
    DWORD tableMask;
    int seen;
    DWORD saved, pause;                     // when what has been read so far was saved, and how long until the next time
    bool changed, failed;                   // failed: out of memory
    char path[300];                         // "PrsmM:\Music\" and what follows
    WCHAR wide[260];
    BYTE song[984];                         // xam's song record
    TagFile file;
};
#define SCAN_ROOT "PrsmM:\\Music\\"
#define SCAN_SKIP (sizeof(SCAN_ROOT) - 1)

static bool HashOld(Scan& s)
{
    DWORD n = 64;
    while (n < (DWORD)s.old->count * 2) n *= 2;
    s.table = (int*)malloc(n * 4);
    if (!s.table) return false;
    memset(s.table, 0, n * 4);
    s.tableMask = n - 1;
    for (int i = 0; i < s.old->count; i++) {
        char path[300];
        DWORD at = PathHash(PathOf(s.old, s.old->songs[i], path)) & s.tableMask;
        while (s.table[at]) at = (at + 1) & s.tableMask;
        s.table[at] = i + 1;
    }
    return true;
}
static const Song* FindOld(const Scan& s, DWORD stamp, const char* path)        // the same file, unchanged
{
    if (!s.table) return NULL;
    for (DWORD at = PathHash(path) & s.tableMask; s.table[at]; at = (at + 1) & s.tableMask) {
        const Song& o = s.old->songs[s.table[at] - 1];
        char was[300];
        if (o.stamp == stamp && !strcmp(PathOf(s.old, o, was), path)) return &o;
    }
    return NULL;
}

// The first scan of a big library takes minutes, and a game ends it: the next one goes on from here. Not when the old index knows more
#define SAVE_PAUSE 60000
static bool Arrange(Index* x);
static bool Save(const Index* x, int file = 0);
static void SaveSoFar(Scan& s)
{
    const DWORD now = GetTickCount();
    if (now - s.saved < s.pause || (s.old && s.x->count <= s.old->count)) return;
    if (Arrange(s.x)) Save(s.x);
    s.saved = GetTickCount();
    s.pause = SAVE_PAUSE + (s.saved - now) * 20;
    LogNotify(0xE8000005, s.x->count, s.saved - now);
}

// The texts of a song in the order of xam's record: title, performer, album, album's artist, genre
enum { TITLE, PERFORMER, OFALBUM, ALBUMARTIST, OFGENRE, TEXTS };
#define TextsIn(s) ((U16 (*)[40])((s).song + 572))
static void TextsOf(const Index* x, const Song& s, U16 (*t)[40])
{
    memset(t, 0, TEXTS * 80);
    TitleOf(x, s, t[TITLE]);
    CopyText(t[PERFORMER], x, s.performer);
    if (s.in[ALBUM] != NOGROUP) {
        const Group& g = x->groups[ALBUM][s.in[ALBUM]];
        CopyText(t[OFALBUM], x, g.name);
        CopyText(t[ALBUMARTIST], x, g.artist);
    } else if (s.in[ARTIST] != NOGROUP) CopyText(t[ALBUMARTIST], x, x->groups[ARTIST][s.in[ARTIST]].name);
    if (s.in[GENRE] != NOGROUP) CopyText(t[OFGENRE], x, x->groups[GENRE][s.in[GENRE]].name);
}
static DWORD ReadSong(Scan& s)              // the file s.path, s.wide is its place in Music: its record into s.song. As MusicTags
{
    U16 (*t)[40] = TextsIn(s);
    const WCHAR* name = s.wide;
    for (const WCHAR* p = s.wide; *p; p++) if (*p == '\\') name = p + 1;
    memset(s.song, 0, sizeof(s.song));
    const DWORD disc = MusicTags(s.path, s.wide, s.file, s.song);
    for (int i = 0; i < TEXTS; i++) t[i][39] = 0;
    // no tags: Artist\Album\song
    const WCHAR* end = name;                // just behind a folder's name and its backslash
    for (int up = 0; up < 2 && end > s.wide; up++) {
        const WCHAR* from = end - 1;
        while (from > s.wide && from[-1] != '\\') from--;
        U16* to = t[up ? PERFORMER : OFALBUM];
        int i = 0;
        if (!to[0]) {
            for (; i < 39 && from + i < end - 1; i++) to[i] = from[i];
            to[i] = 0;
        }
        end = from;
    }
    if (!t[ALBUMARTIST][0]) memcpy(t[ALBUMARTIST], t[PERFORMER], 80);
    if (!t[TITLE][0]) lstrcpynW((WCHAR*)t[TITLE], name, 40);
    return disc;
}
static bool AddSong(Index* x, Song& n, const char* path, const U16 (*t)[40])   // false: no memory
{
    if (!Grow((void**)&x->songs, &x->room, x->count, sizeof(Song))) return false;
    n.performer = ShareText(x, t[PERFORMER]);
    if (!n.performer || !KeepPath(x, n, path, t[TITLE])) return false;
    const int artist = FindGroup(x, ARTIST, t[ALBUMARTIST], t[ALBUMARTIST]), in = FindGroup(x, ALBUM, t[OFALBUM], t[ALBUMARTIST]),
        of = FindGroup(x, GENRE, t[OFGENRE], t[OFGENRE]);
    if ((artist < 0 && t[ALBUMARTIST][0]) || (in < 0 && t[OFALBUM][0]) || (of < 0 && t[OFGENRE][0])) return false;
    n.in[ARTIST] = (U16)artist;             // -1: NOGROUP
    n.in[ALBUM] = (U16)in;
    n.in[GENRE] = (U16)of;
    if (in >= 0) {
        Group& g = x->groups[ALBUM][in];
        g.parent = artist;
        if (g.genre < 0) g.genre = of;
    }
    x->songs[x->count++] = n;
    return true;
}

static void AddFile(Scan& s, const WIN32_FIND_DATAA& fd)
{
    const char* rel = s.path + SCAN_SKIP;
    if (fd.nFileSizeHigh || !ToWide(rel, s.wide, 260)) return;
    if (!(MusicType(s.wide) & 0xC)) return;                 // MP3, WMA and ours
    Song n;
    memset(&n, 0, sizeof(n));
    n.stamp = StampOf(fd);
    const Index* from = s.old;
    const Song* same = FindOld(s, n.stamp, rel);
    if (++s.seen > MOST) return;
    if (!s.x && !same) s.changed = true;
    for (int i = 0; s.edits && i < s.edits->count; i++) {   // these are never older than the index: the power can go before that is saved
        const Song& e = s.edits->songs[i];
        char path[300];
        if (e.stamp != n.stamp || strcmp(PathOf(s.edits, e, path), rel)) continue;
        if (!s.x && same) {
            U16 is[TEXTS][40], (*t)[40] = TextsIn(s);
            TextsOf(from, *same, is);
            TextsOf(s.edits, e, t);
            for (int k = 0; k < TEXTS; k++) if (!Same(is[k], t[k])) s.changed = true;
        }
        same = &e;
        from = s.edits;
    }
    if (!s.x) return;
    if (same) {                             // unchanged: the tags are known
        n = *same;
        TextsOf(from, *same, TextsIn(s));
    } else {
        const DWORD disc = ReadSong(s);
        n.ms = *(DWORD*)(s.song + 976);
        n.track = TrackOf(*(DWORD*)(s.song + 972), disc);
        n.format = (U16)*(DWORD*)(s.song + 980);
        if (disc == NOFILE) n.stamp = ~n.stamp;     // written to just now, by FTP or the ripper: the next scan reads it again
        if (!(n.format & 0xC)) n.format = (U16)MusicType(s.wide);
    }
    if (!AddSong(s.x, n, rel, TextsIn(s))) { s.failed = true; return; }
    SaveSoFar(s);
}

static void Walk(Scan& s, char* end)        // end: where names go in s.path
{
    WIN32_FIND_DATAA fd;
    if (s.changed || s.failed || end + 2 > s.path + sizeof(s.path)) return;
    strcpy(end, "*");
    HANDLE h = FindFirstFileA(s.path, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        int n = (int)strlen(fd.cFileName);
        // . and .. and what a Mac leaves; an album can be "...And Justice for All"
        const char* c = fd.cFileName;
        if ((c[0] == '.' && (!c[1] || c[1] == '_' || (c[1] == '.' && !c[2]))) || (fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) || end + n + 2 > s.path + sizeof(s.path)) continue;
        memcpy(end, fd.cFileName, n + 1);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            end[n] = '\\';
            Walk(s, end + n + 1);
        } else AddFile(s, fd);
    } while (!s.changed && !s.failed && FindNextFileA(h, &fd));
    FindClose(h);
}

typedef int (*Order)(const Index* x, int kind, int a, int b);
static void Sort(const Index* x, int kind, int* v, int n, Order order)
{
    for (int gap = n / 2; gap; gap /= 2)
        for (int i = gap; i < n; i++) {
            int t = v[i], j = i;
            for (; j >= gap && order(x, kind, v[j - gap], t) > 0; j -= gap) v[j] = v[j - gap];
            v[j] = t;
        }
}
static int ByName(const Index* x, int kind, int a, int b)
{
    const Group &g = x->groups[kind][a], &h = x->groups[kind][b];
    int r = Cmp(Wide(x, g.name), Wide(x, h.name));
    return r ? r : kind == ALBUM ? (r = Cmp(Wide(x, g.artist), Wide(x, h.artist))) != 0 ? r : a - b : a - b;
}
static int ByTitle(const Index* x, int, int a, int b)
{
    const Song &s = x->songs[a], &t = x->songs[b];
    U16 u[40], v[40];
    int r = Cmp(TitleOf(x, s, u), TitleOf(x, t, v));
    if (r) return r;
    char p[300], q[300];
    return strcmp(PathOf(x, s, p), PathOf(x, t, q));
}
static DWORD TrackKey(DWORD track) { return track ? track : 0xFFFF; }
static int ByTrack(const Index* x, int, int a, int b)       // songs of one album; a and b are in title order
{
    int r = (int)TrackKey(x->songs[a].track) - (int)TrackKey(x->songs[b].track);
    return r ? r : a - b;
}
static int ByAlbum(const Index* x, int, int a, int b)       // albums are in name order
{
    int r = (int)x->songs[a].in[ALBUM] - (int)x->songs[b].in[ALBUM];
    return r ? r : ByTrack(x, 0, a, b);
}

static bool Arrange(Index* x)               // groups by name, songs by title
{
    int most = x->count, k, i;
    for (k = 0; k < KINDS; k++) if (x->groupCount[k] > most) most = x->groupCount[k];
    int* v = (int*)malloc((most + 1) * 8);
    void* sorted = malloc((most + 1) * (sizeof(Song) > sizeof(Group) ? sizeof(Song) : sizeof(Group)));
    bool ok = v && sorted;
    int* to = v + most;
    for (k = 0; ok && k < KINDS; k++) {
        int n = x->groupCount[k];
        for (i = 0; i < n; i++) v[i] = i;
        Sort(x, k, v, n, ByName);
        Group* g = (Group*)sorted;
        for (i = 0; i < n; i++) { g[i] = x->groups[k][v[i]]; to[v[i]] = i; }
        memcpy(x->groups[k], g, n * sizeof(Group));
        for (i = 0; i < x->count; i++) if (x->songs[i].in[k] != NOGROUP) x->songs[i].in[k] = (U16)to[x->songs[i].in[k]];
        for (i = 0; k != ALBUM && i < x->groupCount[ALBUM]; i++) {
            int& up = k == ARTIST ? x->groups[ALBUM][i].parent : x->groups[ALBUM][i].genre;
            if (up >= 0) up = to[up];
        }
    }
    if (ok) {
        for (i = 0; i < x->count; i++) v[i] = i;
        Sort(x, 0, v, x->count, ByTitle);
        for (i = 0; i < x->count; i++) ((Song*)sorted)[i] = x->songs[v[i]];
        memcpy(x->songs, sorted, x->count * sizeof(Song));
    }
    free(v);
    free(sorted);
    return ok;
}

// ---- the saved index ----
// Header, the three group lists, the songs; strings are a length and the characters. Whatever doesn't check out is
// thrown away: the files are read again.
#define CACHE_FOLDER "PrsmM:\\NXEfix"
#define CACHE        CACHE_FOLDER "\\music.idx"
#define CACHE_NEW    CACHE_FOLDER "\\music.new"
#define CACHE_MAGIC  0x504D4933             // PMI3: change it when tags are read differently
// The same for the EDITED songs alone. Those names are nowhere else: this one must stay readable, and nobody may delete it
#define EDITS        CACHE_FOLDER "\\music.edt"
#define EDITS_NEW    CACHE_FOLDER "\\music.edn"
#define EDITS_MAGIC  0x504D4531             // PME1
struct File {
    HANDLE h;
    BYTE buf[4096];
    DWORD at, have, sum;
    bool bad;
};
static void Put(File& f, const void* p, DWORD n)
{
    const BYTE* b = (const BYTE*)p;
    while (n--) {
        if (f.at == sizeof(f.buf)) {
            DWORD done;
            if (!WriteFile(f.h, f.buf, f.at, &done, NULL) || done != f.at) f.bad = true;
            f.at = 0;
        }
        f.sum = (f.sum ^ *b) * 0x01000193;
        f.buf[f.at++] = *b++;
    }
}
static void Get(File& f, void* p, DWORD n)
{
    BYTE* b = (BYTE*)p;
    while (n--) {
        if (f.at == f.have) {
            f.at = f.have = 0;
            if (f.bad || !ReadFile(f.h, f.buf, sizeof(f.buf), &f.have, NULL) || !f.have) { f.bad = true; f.have = 0; memset(b, 0, n + 1); return; }
        }
        f.sum = (f.sum ^ f.buf[f.at]) * 0x01000193;
        *b++ = f.buf[f.at++];
    }
}
static void PutText(File& f, const U16* s)
{
    U16 n = 0;
    while (s[n]) n++;
    Put(f, &n, 2);
    Put(f, s, n * 2);
}
static void ReadText(File& f, U16* t)
{
    U16 n = 0;
    Get(f, &n, 2);
    if (n > 39) { f.bad = true; n = 0; }
    Get(f, t, n * 2);
    t[n] = 0;
}
static Text GetText(File& f, Index* x)
{
    U16 t[40];
    ReadText(f, t);
    Text s = ShareText(x, t);
    if (!s) f.bad = true;
    return s;
}

static bool Finish(File& f)                 // after the last Put: the sum, and all of it on the disk. false: it isn't
{
    DWORD sum = f.sum, done;
    Put(f, &sum, 4);
    if (!WriteFile(f.h, f.buf, f.at, &done, NULL) || done != f.at || !FlushFileBuffers(f.h)) f.bad = true;
    CloseHandle(f.h);
    return !f.bad;
}
static bool Save(const Index* x, int file)  // file 1: EDITS
{
    const char *const to = file ? EDITS : CACHE, *const made = file ? EDITS_NEW : CACHE_NEW;
    bool ok = false;
    File* f = (File*)malloc(sizeof(File));
    if (!f) return false;
    memset(f, 0, sizeof(File));
    CreateDirectoryA(CACHE_FOLDER, NULL);
    MoveFileA(made, to);                    // the last one got no further than to delete the old file: this is the only one. Fails otherwise
    f->h = CreateFileA(made, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f->h != INVALID_HANDLE_VALUE) {
        DWORD head[5] = { file ? EDITS_MAGIC : CACHE_MAGIC, x->count, x->groupCount[ALBUM], x->groupCount[ARTIST], x->groupCount[GENRE] };
        int i, k;
        Put(*f, head, sizeof(head));
        for (k = 0; k < KINDS; k++)
            for (i = 0; i < x->groupCount[k]; i++) {
                const Group& g = x->groups[k][i];
                int up[2] = { g.parent, g.genre };
                PutText(*f, Wide(x, g.name));
                PutText(*f, Wide(x, g.artist));
                Put(*f, up, sizeof(up));
            }
        for (i = 0; i < x->count; i++) {
            const Song& s = x->songs[i];
            char path[300];
            U16 n = (U16)strlen(PathOf(x, s, path)), title[40];
            DWORD v[5] = { 0, s.stamp, 0, s.ms, ((DWORD)s.track << 16) | s.format };
            int in[KINDS];
            for (k = 0; k < KINDS; k++) in[k] = s.in[k] == NOGROUP ? -1 : s.in[k];
            Put(*f, &n, 2);
            Put(*f, path, n);
            PutText(*f, TitleOf(x, s, title));
            PutText(*f, Wide(x, s.performer));
            Put(*f, v, sizeof(v));
            Put(*f, in, sizeof(in));
        }
        if (!Finish(*f)) DeleteFileA(made);
        else {
            DeleteFileA(to);
            ok = MoveFileA(made, to) != 0;
        }
    }
    free(f);
    return ok;
}

static Index* NewIndex()
{
    Index* x = (Index*)malloc(sizeof(Index));
    if (!x) return NULL;
    memset(x, 0, sizeof(Index));
    x->refs = 1;
    return x;
}
static void* Move(BYTE*& to, const void* from, DWORD size)
{
    void* p = memcpy(to, from, size);
    to += size;
    return p;
}
static Index* Pack(const Index* x)          // the copy in the system's pages; NULL: too big
{
    DWORD size = sizeof(Index) + x->blockCount * 4 + x->count * sizeof(Song);
    int k, i;
    for (k = 0; k < KINDS; k++) size += x->groupCount[k] * sizeof(Group);
    Index* p = (Index*)PageAlloc(size, INDEX_SPARE + x->blockCount);
    if (!p) return NULL;
    memcpy(p, x, sizeof(Index));
    p->refs = 1;
    p->pages = true;
    p->shared = NULL;
    BYTE* to = (BYTE*)(p + 1);
    p->blocks = (BYTE**)Move(to, x->blocks, x->blockCount * 4);
    p->songs = (Song*)Move(to, x->songs, x->count * sizeof(Song));
    for (k = 0; k < KINDS; k++) {
        p->groups[k] = (Group*)Move(to, x->groups[k], x->groupCount[k] * sizeof(Group));
        p->linked[k] = false;               // the dash may be at it
    }
    for (i = 0; i < x->blockCount; i++) {
        DWORD n = i == x->blockCount - 1 ? x->used : BLOCK;
        BYTE* b = (BYTE*)PageAlloc(n, INDEX_SPARE);
        if (!b) { p->blockCount = i; Put(p); return NULL; }
        p->blocks[i] = (BYTE*)memcpy(b, x->blocks[i], n);
    }
    return p;
}

static Index* Load(int file = 0)
{
    File* f = (File*)malloc(sizeof(File));
    Index* x = NewIndex();
    bool ok = false;
    if (f) {
        memset(f, 0, sizeof(File));
        f->h = CreateFileA(file ? EDITS : CACHE, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        // Save got no further than to delete the old one
        if (f->h == INVALID_HANDLE_VALUE) f->h = CreateFileA(file ? EDITS_NEW : CACHE_NEW, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    }
    if (f && f->h != INVALID_HANDLE_VALUE) {
        DWORD head[5];
        int i, k;
        Get(*f, head, sizeof(head));
        ok = x && !f->bad && head[0] == (file ? EDITS_MAGIC : CACHE_MAGIC) && head[1] <= MOST && head[2] <= MOST && head[3] <= MOST && head[4] <= MOST;
        for (k = 0; ok && k < KINDS; k++) {
            x->groups[k] = (Group*)malloc((head[2 + k] + 1) * sizeof(Group));
            if (!x->groups[k]) ok = false;
            else x->groupRoom[k] = head[2 + k] + 1;
        }
        if (ok) {
            x->songs = (Song*)malloc((head[1] + 1) * sizeof(Song));
            x->room = head[1] + 1;
            ok = x->songs != NULL;
        }
        for (k = 0; ok && k < KINDS; k++)
            for (i = 0; ok && i < (int)head[2 + k]; i++) {
                Group& g = x->groups[k][i];
                int up[2];
                g.name = GetText(*f, x);
                g.artist = GetText(*f, x);
                Get(*f, up, sizeof(up));
                ok = !f->bad && up[0] >= -1 && up[0] < (int)head[2 + ARTIST] && up[1] >= -1 && up[1] < (int)head[2 + GENRE];
                if (!ok) break;
                g.hash = NameHash(Wide(x, g.name));
                g.stock = NONE;
                g.parent = up[0];
                g.genre = up[1];
                g.gone = 0;
                x->groupCount[k]++;
            }
        for (i = 0; ok && i < (int)head[1]; i++) {
            Song& s = x->songs[i];
            U16 n = 0;
            char path[300];                 // as in Scan
            U16 title[40];
            DWORD v[5];
            int in[KINDS];
            Get(*f, &n, 2);
            ok = n > 0 && n < sizeof(path);
            if (!ok) break;
            Get(*f, path, n);
            path[n] = 0;
            ReadText(*f, title);
            s.performer = GetText(*f, x);
            Get(*f, v, sizeof(v));
            Get(*f, in, sizeof(in));
            ok = !f->bad && KeepPath(x, s, path, title);
            for (k = 0; k < KINDS; k++) {
                if (in[k] < -1 || in[k] >= (int)head[2 + k]) ok = false;
                s.in[k] = (U16)in[k];
            }
            if (!ok) break;
            s.stamp = v[1];
            s.ms = v[3];
            s.track = (U16)(v[4] >> 16);
            s.format = (U16)v[4];
            x->count++;
        }
        if (ok) {
            DWORD sum = f->sum, saved = 0;
            Get(*f, &saved, 4);
            ok = !f->bad && saved == sum;
        }
        CloseHandle(f->h);
    }
    free(f);
    if (!ok && x) { Put(x); x = NULL; }
    return x;
}

static bool Publish(Index* x, Index* was)   // false: it was made from an index that isn't the current one any more. Takes the reference to x
{
    KeEnterCriticalRegion();                // or the old one stays for good
    Lock();
    const bool ok = g_index == was;
    if (ok) {
        g_index = x;
        g_kept = x->pages;
    }
    Unlock();
    Put(ok ? was : x);
    KeLeaveCriticalRegion();
    return ok;
}
static bool ToPages()                       // the index for games; false: too big
{
    KeEnterCriticalRegion();
    Index *x = Grab(), *p = NULL;
    if (x && !x->pages && (p = Pack(x)) != NULL) Publish(p, x);     // not if Delete was faster: its index is in the pages too
    bool ok = p || (x && x->pages);
    Put(x);
    KeLeaveCriticalRegion();
    return ok;
}
static void Changed() { ((void (*)(DWORD, DWORD))0x816A93C8)(0x8A000006, 0); }       // the library: the dash reads it again

static bool TagsBack();
static DWORD WINAPI ScanThread(LPVOID)
{
    DWORD start = GetTickCount();
    MusicScanLink();
    TagsBack();
    if (!g_index) {                         // first since power-on: what the last scan found, until this one is done
        Index* x = Load();
        LogNotify(0xE8000001, x ? x->count : 0, GetTickCount() - start);
        if (x) {
            Publish(x, NULL);
            LogNotify(0xE8000004, ToPages(), 0);        // 0: not in games
            Changed();
        }
    }
    start = GetTickCount();
    Scan* s = (Scan*)malloc(sizeof(Scan));
    if (s) {
        memset(s, 0, sizeof(Scan));
        strcpy(s->path, SCAN_ROOT);
        s->old = Hold();
        s->edits = Load(1);
        if (s->old && HashOld(*s)) {
            Walk(*s, s->path + SCAN_SKIP);
            if (!s->changed && (s->seen < MOST ? s->seen : MOST) != s->old->count) s->changed = true;
        } else s->changed = true;
        if (s->changed && (s->x = NewIndex()) != NULL) {
            s->changed = false;
            s->seen = 0;
            s->saved = GetTickCount();
            s->pause = SAVE_PAUSE;
            Walk(*s, s->path + SCAN_SKIP);
            LogNotify(0xE8000000, s->x->count, GetTickCount() - start);     // songs, ms
            if (!s->failed && Arrange(s->x)) {
                InterlockedIncrement(&s->x->refs);
                if (Publish(s->x, s->old)) {
                    Changed();
                    Release(s->old);        // makes room for the new one
                    s->old = NULL;
                    Save(s->x);             // first: what is in the pages counts as saved
                    LogNotify(0xE8000004, ToPages(), 0);
                } else g_scanAgain = 1;     // songs were deleted meanwhile, and this one may still have them
            } else LogNotify(0xE8000002, 0, 0);     // no memory: the old index stays
        } else {
            LogNotify(0xE8000003, s->seen, GetTickCount() - start);     // nothing changed
            ToPages();                      // there may be more room than the last time
            if (g_unsaved) {
                g_unsaved = false;
                Index* x = Hold();          // may be newer than s->old
                if (x && !Save(x)) g_unsaved = true;
                Release(x);
            }
        }
        Release(s->old);
        Put(s->x);
        Put(s->edits);
        free(s->table);
        free(s);
    }
    g_scanTick = GetTickCount();
    InterlockedExchange(&g_scanning, 0);
    __sync();
    if (g_scanAgain) LibraryScan();
    return 0;
}

// On one of the dash's threads: file I/O needs a thread of a title's
void LibraryScan()
{
    while (InterlockedCompareExchange(&g_scanning, 1, 0)) {
        InterlockedExchange(&g_scanAgain, 1);
        __sync();                           // seen by the thread before this looks whether it has ended; there the other way round
        if (g_scanning) return;             // its thread sees it when it ends
    }
    g_scanAgain = 0;
    DWORD id;
    HANDLE t = CreateThread(NULL, 0x20000, ScanThread, NULL, CREATE_SUSPENDED, &id);    // stack for deep folders
    if (!t) { g_scanning = 0; return; }
    XSetThreadProcessor(t, 3);              // not where the dash draws
    ResumeThread(t);
    CloseHandle(t);
}
void LibraryReset()                         // a new dash: the last one's threads and memory are gone, whatever they held
{
    g_scanning = g_scanAgain = g_lock = g_tagLock = 0;
    g_dashes++;
    if (!g_kept) g_index = NULL;
    for (int i = 0; i < 4; i++) {
        Index* x = g_held[i];
        g_held[i] = NULL;
        if (Kept(x)) Put(x);
    }
}
void LibraryDatabaseChanged() { g_databaseChanged = true; }

// ---- merged lists ----
#define MAGIC 0x4D757369
struct Merge {                              // behind the stock state (11 words) in the 3 KB a request has for its source
    DWORD magic;
    bool stock, info;                       // the database is open; stock songs are read one by one
    Index* x;
    DWORD dash;                             // g_dashes
    DWORD* refs;                            // OURS | index into x, or position in the stock list. NULL: all of x in its order
    DWORD* ids;                             // the stock list's record ids, behind refs
    DWORD total, pos, last, flags;
    bool filled;
    int kind;                               // KINDS: songs
};
#define OURS 0x80000000
static Merge& Of(DWORD* st) { return *(Merge*)(st + 16); }
static bool Alive(const Merge& m) { return Kept(m.x) || (m.dash == g_dashes && DashRunning()); }      // a list can outlive the dash
static void Drop(DWORD* st)
{
    Merge& m = Of(st);
    if (m.magic != MAGIC) return;
    free(m.refs);
    if (Alive(m)) Put(m.x);
    memset(&m, 0, sizeof(m));
}

// The dash's pages keep an album's item, and with it the id, while a scan changes the index: the id comes from the names, not from the place.
// No record of the database has such an id
static DWORD GroupId(const Index* x, int kind, int i)
{
    const Group& g = x->groups[kind][i];
    DWORD h = g.hash;
    if (kind == ALBUM) h = (h ^ h >> 15) * 0x01000193 ^ NameHash(Wide(x, g.artist));
    return 0x40000000 | (h & 0x3FFFFFFF);
}
// Two of many thousand names can have the same id: a second one goes behind it
static DWORD GroupCheck(const Index* x, int kind, int i)
{
    const Group& g = x->groups[kind][i];
    return NameHash(Wide(x, g.artist), NameHash(Wide(x, g.name), 0x9E3779B9)) | 1;
}
static int GroupOf(const Index* x, int kind, const DWORD* d)        // d: an item's type, id and check. -1: not there any more
{
    int with = -1;                          // the id alone will do: whoever makes an item knows only of type and id
    for (int i = x->groupCount[kind] - 1; i >= 0; i--)
        if (GroupId(x, kind, i) == d[1]) {
            with = i;
            if (GroupCheck(x, kind, i) == d[2]) break;
        }
    return with;
}
#ifdef DELETE_FILES
#define SongSum(x, s, path) (PathHash(PathOf(x, s, path)) * ((s).stamp | 1))
// Other when a song comes, goes or changes. Not when Delete takes one: the page the user goes back to has the album's item from before,
// and "Delete Album" there means what is left
static DWORD SongsOf(const Index* x, int album)
{
    DWORD sum = x->groups[ALBUM][album].gone;
    char path[300];
    for (int i = 0; i < x->count; i++) if (x->songs[i].in[ALBUM] == album) sum += SongSum(x, x->songs[i], path);
    return sum | 1;
}
#endif

static int ItemSize(int kind) { return kind == KINDS ? 984 : 820; }
static FillFn StockFill(int size) { return (FillFn)STOCK(size == 820 ? 0x1C : size == 664 ? 0x14 : 0x20); }

// Reads a whole stock list, opened in st: calls each(context, position, item)
#define BATCH 16
typedef void (*Each)(void* context, DWORD at, const BYTE* item);
static bool ReadStock(void* self, const DWORD* opened, int size, DWORD total, Each each, void* context)
{
    BYTE* items = (BYTE*)malloc(BATCH * size);
    if (!items) return false;
    DWORD st[16], at = 0;
    memcpy(st, opened, sizeof(st));
    st[6] = st[7] = 0;                      // from the start, no shuffling
    while (at < total) {
        DWORD got = 0, want = total - at < BATCH ? total - at : BATCH;
        memset(items, 0, BATCH * size);
        if (StockFill(size)(self, st, 1, items, want, &got) < 0 || !got) break;
        for (DWORD i = 0; i < got && at < total; i++) each(context, at++, items + i * size);
    }
    free(items);
    return at == total;
}

struct LinkContext { Index* x; int kind; };
static void LinkEach(void* p, DWORD, const BYTE* item)
{
    LinkContext& c = *(LinkContext*)p;
    int i = FindGroup(c.x, c.kind, (const U16*)(item + 572), (const U16*)(item + 656), false);
    if (i >= 0) c.x->groups[c.kind][i].stock = *(const DWORD*)(item + 48);
}

static void LinkAll(void* self, Index* x, int kind)         // which of our groups the database has too
{
    if (g_databaseChanged) {
        g_databaseChanged = false;
        x->linked[ALBUM] = x->linked[ARTIST] = x->linked[GENRE] = false;
    }
    if (x->linked[kind]) return;
    for (int i = 0; i < x->groupCount[kind]; i++) x->groups[kind][i].stock = NONE;
    DWORD st[32];
    int opened = 0, sorted = 0, total = 0;
    memset(st, 0, sizeof(st));
    if (((OpenFn)STOCK(0x10))(self, NULL, 8 << kind, 1, 1, 0, 0, st, &opened, &sorted, &total) >= 0 && opened) {
        LinkContext c = { x, kind };
        x->linked[kind] = ReadStock(self, st, 820, total, LinkEach, &c);
    }
    if (opened) ((CloseFn)STOCK(0x2C))(self, 8 << kind, st);
}

struct MergeContext {
    const Index* x;
    const int* list;                        // our items, in order
    int count, kind, order;                 // order: 0 name or title, 1 track, 2 album and track
    DWORD* ids;
    int* before;                            // how many of ours go before each stock item
};
static void MergeEach(void* p, DWORD at, const BYTE* item)
{
    MergeContext& c = *(MergeContext*)p;
    c.ids[at] = *(const DWORD*)(item + 48);
    const U16* name = (const U16*)(item + 572);
    int lo = at ? c.before[at - 1] : 0, hi = c.count;
    while (lo < hi) {
        int mid = (lo + hi) / 2, r = 0;
        if (c.kind < KINDS) r = Cmp(Wide(c.x, c.x->groups[c.kind][c.list[mid]].name), name);
        else {
            const Song& s = c.x->songs[c.list[mid]];
            if (c.order == 2) r = Cmp(s.in[ALBUM] != NOGROUP ? Wide(c.x, c.x->groups[ALBUM][s.in[ALBUM]].name) : (const U16*)L"\xFFFF", (const U16*)(item + 732));
            U16 title[40];
            if (!r) r = c.order ? (int)TrackKey(s.track) - (int)TrackKey(*(const DWORD*)(item + 972)) : Cmp(TitleOf(c.x, s, title), name);
        }
        if (r < 0) lo = mid + 1; else hi = mid;
    }
    c.before[at] = lo;
}

static int Open(void* self, const DWORD* c, DWORD mask, DWORD kind, DWORD sort, DWORD start, DWORD flags,
    DWORD* st, int* opened, int* sorted, int* total)
{
    Drop(st);
    const OpenFn stockOpen = (OpenFn)STOCK(0x10);
    const int what = mask == 1 ? KINDS : mask == 8 ? ALBUM : mask == 16 ? ARTIST : mask == 32 ? GENRE : -1;
    const DWORD type = c ? c[11] : 8, id = c ? c[12] : 0;
    if (mask == 8 && !c && !g_scanning && GetTickCount() - g_scanTick > 30000 && DashRunning() && KeGetCurrentProcessType() == 1) LibraryScan();
    Index* x = what >= 0 && (!c || (c[0] == 0 && type >= 3 && type <= 5)) ? Hold() : NULL;
    if (!x) return stockOpen(self, c, mask, kind, sort, start, flags, st, opened, sorted, total);

    int group = -1, filter = c ? type - 3 : -1, i, n = 0;
    bool only = false;                      // a group the database doesn't have
    if (c) {
        if (id & 0x40000000) {
            only = true;
            group = GroupOf(x, filter, c + 11);
        } else {
            LinkAll(self, x, filter);
            for (i = 0; i < x->groupCount[filter]; i++) if (x->groups[filter][i].stock == id) { group = i; break; }
        }
    }
    if (what < KINDS) {                     // artists and genres show how many albums they have
        LinkAll(self, x, ALBUM);
        LinkAll(self, x, what);
    }

    // ours
    int* list = (int*)malloc((x->count + x->groupCount[ALBUM] + x->groupCount[ARTIST] + x->groupCount[GENRE] + 1) * 4);
    if (list && (!c || group >= 0)) {
        if (what == KINDS) {
            for (i = 0; i < x->count; i++) if (!c || x->songs[i].in[filter] == group) list[n++] = i;
        } else for (i = 0; i < x->groupCount[what]; i++) {
            const Group& g = x->groups[what][i];
            if (g.stock != NONE) continue;  // the stock item stands for both
            if (!c || (filter == ARTIST && g.parent == group)) list[n++] = i;
        }
    }
    if (list && group >= 0 && what == ALBUM && filter == GENRE) {           // the albums with a song of it
        int *has = (int*)malloc((x->groupCount[ALBUM] + 1) * 4);
        if (has) {
            memset(has, 0, x->groupCount[ALBUM] * 4);
            for (i = 0; i < x->count; i++) if (x->songs[i].in[GENRE] == group && x->songs[i].in[ALBUM] != NOGROUP) has[x->songs[i].in[ALBUM]] = 1;
            for (i = 0; i < x->groupCount[ALBUM]; i++) if (has[i] && x->groups[ALBUM][i].stock == NONE) list[n++] = i;
            free(has);
        }
    }
    int r = 0, stock = 0;
    bool open = false;
    if (!only) {
        r = stockOpen(self, c, mask, kind, sort, start, flags, st, opened, sorted, total);
        open = r >= 0 && *opened;
        if (open) stock = *total;
        if (!n || (!open && c)) { free(list); Release(x); return r; }           // nothing of ours, or not a list
    }
    MergeContext mc;
    mc.x = x; mc.list = list; mc.count = n; mc.kind = what;
    mc.order = what < KINDS ? 0 : filter == ALBUM ? 1 : filter == ARTIST && sort == 4 ? 2 : 0;
    if (mc.order) Sort(x, 0, list, n, mc.order == 1 ? ByTrack : ByAlbum);
    mc.ids = (DWORD*)malloc((stock + 1) * 4);
    mc.before = (int*)malloc((stock + 1) * 4);
    bool ok = list && mc.ids && mc.before;
    if (ok && stock) ok = ReadStock(self, st, ItemSize(what), stock, MergeEach, &mc);
    const DWORD at = stock + n;
    DWORD* refs = NULL;
    if (ok && (stock || c || n != (what == KINDS ? x->count : x->groupCount[what]))) {
        KeEnterCriticalRegion();            // until st has it
        refs = (DWORD*)PageAlloc((at + stock + 1) * 4, LIST_SPARE);
        if (!refs) { KeLeaveCriticalRegion(); ok = false; }
    } else if (ok) KeEnterCriticalRegion();
    if (!ok) {                              // the stock list alone, as it was opened
        free(list); free(mc.ids); free(mc.before);
        Release(x);
        if (open) return r;
        *opened = 0;
        return E_OUTOFMEMORY;
    }
    if (refs) {
        DWORD to = 0;
        int k = 0;
        for (i = 0; i < stock; i++) {
            while (k < mc.before[i]) refs[to++] = OURS | list[k++];
            refs[to++] = i;
        }
        while (k < n) refs[to++] = OURS | list[k++];
        memcpy(refs + at, mc.ids, stock * 4);
    }

    Merge& m = Of(st);
    m.magic = MAGIC;
    m.stock = open;
    m.info = mc.order == 2;
    m.x = x;
    Release(x, false);
    m.dash = g_dashes;
    m.refs = refs;
    m.ids = refs + at;
    m.total = at;
    m.pos = start < at ? start : 0;
    m.last = 0;
    m.flags = flags;
    m.filled = false;
    m.kind = what;
    KeLeaveCriticalRegion();
    free(list);
    free(mc.ids);
    free(mc.before);
    *opened = *sorted = 1;
    *total = at;
    return 0;
}

static void PutSong(const Index* x, const Song& s, BYTE* item, int size)
{
    *(DWORD*)(item + 40) = 0;
    memset(item + 44, 0, 528);
    char path[300];
    ToWide(PathOf(x, s, path), (WCHAR*)(item + 44), 260);
    item[566] = 1;
    TitleOf(x, s, (U16*)(item + 572));
    if (size == 664) {
        *(DWORD*)(item + 652) = s.format & ~EDITED;
        *(DWORD*)(item + 656) = s.ms;
        return;
    }
    CopyText(item + 652, x, s.performer);
    if (s.in[ALBUM] != NOGROUP) CopyText(item + 732, x, x->groups[ALBUM][s.in[ALBUM]].name);
    if (s.in[ARTIST] != NOGROUP) CopyText(item + 812, x, x->groups[ARTIST][s.in[ARTIST]].name);
    if (s.in[GENRE] != NOGROUP) CopyText(item + 892, x, x->groups[GENRE][s.in[GENRE]].name);
    *(DWORD*)(item + 972) = s.track & 1023;
    *(DWORD*)(item + 976) = s.ms;
    *(DWORD*)(item + 980) = s.format & ~EDITED;
}
static int AlbumsIn(const Index* x, int kind, int group)    // that the database doesn't have
{
    int n = 0;
    for (int i = 0; i < x->groupCount[ALBUM]; i++) {
        const Group& g = x->groups[ALBUM][i];
        n += g.stock == NONE && (kind == ARTIST ? g.parent : g.genre) == group;
    }
    return n;
}
static void PutGroup(const Index* x, int kind, int i, BYTE* item)
{
    const Group& g = x->groups[kind][i];
    *(DWORD*)(item + 40) = *(DWORD*)(item + 44) = 3 + kind;
    *(DWORD*)(item + 48) = GroupId(x, kind, i);
    *(DWORD*)(item + 52) = GroupCheck(x, kind, i);
    CopyText(item + 572, x, g.name);
    if (kind == ALBUM) {
#ifdef DELETE_FILES
        *(DWORD*)(item + 56) = SongsOf(x, i);
#endif
        CopyText(item + 656, x, g.artist);
        if (g.genre >= 0) CopyText(item + 736, x, x->groups[GENRE][g.genre].name);
    } else *(DWORD*)(item + 656) = AlbumsIn(x, kind, i);
}

static DWORD RefAt(const Merge& m, DWORD i) { return m.refs ? m.refs[i] : OURS | i; }
static int Emit(void* self, const DWORD* st, const Merge& m, DWORD at, DWORD n, BYTE* items, int size)
{
    for (DWORD i = 0; i < n; ) {
        DWORD ref = RefAt(m, at + i);
        BYTE* item = items + i * size;
        if (ref & OURS) {
            if (m.kind == KINDS) PutSong(m.x, m.x->songs[ref & ~OURS], item, size);
            else PutGroup(m.x, m.kind, ref & ~OURS, item);
            i++;
            continue;
        }
        if (m.info && size == 984) {
            DWORD d[143];
            memset(d, 0, sizeof(d));
            d[0] = 2;
            d[1] = m.ids[ref];
            int r = ((int (*)(void*, DWORD*, BYTE*))STOCK(0x30))(self, d, item);
            if (r < 0) return r;
            i++;
            continue;
        }
        DWORD run = 1, got = 0, s[16];
        while (i + run < n && RefAt(m, at + i + run) == ref + run) run++;
        memcpy(s, st, sizeof(s));
        s[5] = ref ? m.ids[ref - 1] : NONE;                 // go on after this one
        s[6] = s[7] = 0;
        int r = StockFill(size)(self, s, 1, item, run, &got);
        if (r < 0) return r;
        if (got != run) return E_FAIL;
        if (m.kind == ARTIST || m.kind == GENRE)
            for (DWORD k = 0; k < run; k++)
                for (int g = 0; g < m.x->groupCount[m.kind]; g++)
                    if (m.x->groups[m.kind][g].stock == m.ids[ref + k]) *(DWORD*)(item + k * size + 656) += AlbumsIn(m.x, m.kind, g);
        i += run;
    }
    return 0;
}

static int Fill(void* self, DWORD* st, int forward, BYTE* items, DWORD n, DWORD* got, int size)
{
    Merge& m = Of(st);
    if (m.magic != MAGIC) return StockFill(size)(self, st, forward, items, n, got);
    *got = 0;
    if ((m.kind == KINDS) == (size == 820)) return E_ARG;
    if (!m.total || !n || !Alive(m)) return 1;
    if (m.flags & 2) {                      // one at random
        int r = Emit(self, st, m, (__mftb32() >> 4) % m.total, 1, items, size);
        if (r >= 0) *got = 1;
        return r;
    }
    DWORD at, k;
    if (forward) {
        at = m.filled ? m.pos + m.last : m.pos;
        if (at >= m.total) at = 0;          // the list is a ring
        k = n < m.total - at ? n : m.total - at;
    } else {
        if (!m.filled) return (int)0x8000FFFF;
        DWORD end = m.pos ? m.pos : m.total;
        k = n < end ? n : end;
        at = end - k;
    }
    int r = Emit(self, st, m, at, k, items, size);
    if (r < 0) return r;
    m.pos = at;
    m.last = k;
    m.filled = true;
    *got = k;
    return k < n ? 1 : 0;
}
static int Fill664(void* self, DWORD* st, int f, BYTE* items, DWORD n, DWORD* got) { return Fill(self, st, f, items, n, got, 664); }
static int Fill820(void* self, DWORD* st, int f, BYTE* items, DWORD n, DWORD* got) { return Fill(self, st, f, items, n, got, 820); }
static int Fill984(void* self, DWORD* st, int f, BYTE* items, DWORD n, DWORD* got) { return Fill(self, st, f, items, n, got, 984); }

static int Close(void* self, DWORD mask, DWORD* st)
{
    bool stock = Of(st).magic != MAGIC || Of(st).stock;
    Drop(st);
    return stock ? ((CloseFn)STOCK(0x2C))(self, mask, st) : 0;
}

// ---- single songs: d is the record from +44 on ----
static bool IsStock(const DWORD* d) { return d[0] == 2 || d[0] == 9; }

static int SongOf(const Index* x, const WCHAR* path, int flags)     // the song at that place, with one of these flags (0: any); -1: none
{
    char p[300];
    WCHAR wide[260];
    int i = x ? x->count - 1 : -1;
    for (; i >= 0; i--) if ((!flags || x->songs[i].format & flags) && ToWide(PathOf(x, x->songs[i], p), wide, 260) && !wcscmp(wide, path)) break;
    return i;
}
static int Info(void* self, const DWORD* d, BYTE* song)
{
    if (IsStock(d)) return ((int (*)(void*, const DWORD*, BYTE*))STOCK(0x30))(self, d, song);
    if ((const BYTE*)d != song + 44) memcpy(song + 44, d, 528);
    MusicInfo((const WCHAR*)(song + 44), song);
    Index* x = Hold();
    const int i = SongOf(x, (const WCHAR*)(song + 44), EDITED);
    if (i >= 0) PutSong(x, x->songs[i], song, 984);
    Release(x);
    return 0;                               // a file that is gone must not fail the playlist it is in
}
static int Stream(void* self, const DWORD* d, int type, int format, void** out)
{
    if (IsStock(d)) return ((int (*)(void*, const DWORD*, int, int, void**))STOCK(0x34))(self, d, type, format, out);
    return MusicOpen((const WCHAR*)d, type, out);
}

// ---- deleting ----
#ifdef DELETE_FILES
// The dash asks first ("This will permanently delete it from the hard drive"), and takes the songs out of what is playing.
// What goes is what the user saw when he said yes, or nothing: the item must have the names, and an album the very songs, that the index
// has now, and each file must be the one that was read. Folders stay, and what isn't in the index: covers, hidden and half-copied files.
#define CHANGED HRESULT_FROM_WIN32(ERROR_FILE_INVALID)
static int DeleteSongs(const Index* x, const int* list, int n)
{
    for (int pass = 0; pass < 2; pass++)            // first looks whether all can go
        for (int i = 0; i < n; i++) {
            const Song& s = x->songs[list[i]];
            char path[SCAN_SKIP + 300];
            strcpy(path, SCAN_ROOT);
            PathOf(x, s, path + SCAN_SKIP);
            for (int tries = 0; ; tries++) {
                WIN32_FIND_DATAA fd;
                bool ok = false;
                HANDLE h = FindFirstFileA(path, &fd);
                if (h != INVALID_HANDLE_VALUE) {
                    FindClose(h);
                    if ((fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) || fd.nFileSizeHigh || StampOf(fd) != s.stamp) return CHANGED;
                    if (pass) ok = DeleteFileA(path) != 0;
                    else {
                        h = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
                        ok = h != INVALID_HANDLE_VALUE;
                    }
                }
                const DWORD e = GetLastError();
                if (!pass && ok) CloseHandle(h);
                if (ok || e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_NO_MORE_FILES) break;
                if (e != ERROR_SHARING_VIOLATION || tries == 10) return HRESULT_FROM_WIN32(e);
                Sleep(50);                          // the player is just closing it
            }
        }
    return 0;
}
static int Find(const Index* x, const DWORD* item, bool group, int* list)   // the songs to delete; 0: the item isn't what the index has
{
    const U16 *name = (const U16*)(item + 143), *artist = (const U16*)((const BYTE*)item + (group ? 656 : 652)), *of = (const U16*)(item + 183);
    int n = 0, i, album = group ? GroupOf(x, ALBUM, item + 11) : -1;
    if (group) {
        if (album < 0 || item[13] != GroupCheck(x, ALBUM, album) || item[14] != SongsOf(x, album)) return 0;
        const Group& g = x->groups[ALBUM][album];
        if (wcscmp((const WCHAR*)Wide(x, g.name), (const WCHAR*)name) || wcscmp((const WCHAR*)Wide(x, g.artist), (const WCHAR*)artist)) return 0;
    }
    for (i = 0; i < x->count; i++) {
        const Song& s = x->songs[i];
        if (!group) {
            char path[300];
            WCHAR wide[260];
            U16 title[40];
            if (!ToWide(PathOf(x, s, path), wide, 260) || wcscmp(wide, (const WCHAR*)(item + 11))) continue;
            // "Now Playing" has the file's own tags, where performer and album can be missing that the index takes from the folder
            if (wcscmp((const WCHAR*)TitleOf(x, s, title), (const WCHAR*)name) ||
                (artist[0] && wcscmp((const WCHAR*)Wide(x, s.performer), (const WCHAR*)artist)) ||
                (of[0] && (s.in[ALBUM] == NOGROUP || wcscmp((const WCHAR*)Wide(x, x->groups[ALBUM][s.in[ALBUM]].name), (const WCHAR*)of)))) return 0;
        } else if (s.in[ALBUM] != album) continue;
        list[n++] = i;
    }
    return group || n == 1 ? n : 0;
}
// The index without these songs (in rising order) and without the groups that nothing is in any more. xam sends 8A000006 as soon as Delete is
// back; the dash reads its list again when the user is on the page before (9223D648), and that is long before a scan is done.
// false: a scan has put another index there. No memory: the scan does it
static __forceinline bool Without(Index* x, const int* list, int n)
{
    bool ok = true;
    KeEnterCriticalRegion();
    Index* p = Pack(x);
    if (p) {
        for (int m = 0; m < n; m++) {
            const int at = list[m] - m;
            const Song s = p->songs[at];
            char path[300];
            p->count--;
            memmove(p->songs + at, p->songs + at + 1, (p->count - at) * sizeof(Song));
            if (s.in[ALBUM] != NOGROUP) {
                Group& a = p->groups[ALBUM][s.in[ALBUM]];
                a.gone += SongSum(p, s, path);
                if (a.genre == s.in[GENRE]) a.genre = -1;       // found again below
            }
            for (int k = 0; k < KINDS; k++) {
                const int g = s.in[k];
                int i = 0;
                if (g == NOGROUP) continue;
                while (i < p->count && p->songs[i].in[k] != g) i++;
                if (i < p->count) continue;
                p->groupCount[k]--;
                memmove(p->groups[k] + g, p->groups[k] + g + 1, (p->groupCount[k] - g) * sizeof(Group));
                for (i = 0; i < p->count; i++) if (p->songs[i].in[k] != NOGROUP && p->songs[i].in[k] > g) p->songs[i].in[k]--;
                for (i = 0; k != ALBUM && i < p->groupCount[ALBUM]; i++) {
                    int& up = k == ARTIST ? p->groups[ALBUM][i].parent : p->groups[ALBUM][i].genre;
                    if (up >= g) up--;
                }
            }
            for (int i = 0; i < p->count; i++) {
                const Song& t = p->songs[i];
                if (t.in[ALBUM] != NOGROUP && t.in[GENRE] != NOGROUP && p->groups[ALBUM][t.in[ALBUM]].genre < 0) p->groups[ALBUM][t.in[ALBUM]].genre = t.in[GENRE];
            }
        }
        ok = Publish(p, x);
        if (ok) g_unsaved = true;
    }
    KeLeaveCriticalRegion();
    return ok;
}
static bool IsTheirs(const DWORD* item, bool group)
{
    return item[0] || (group ? item[11] < 3 || item[11] > 5 || item[12] == NONE || !(item[12] & 0x40000000) : item[11] < 0x10000);
}
// In place of sub_81861948 (a song or a playlist's song) and sub_81861960 (an album, artist, genre or playlist)
static int Delete(const DWORD* item, bool group)
{
    typedef int (*Stock)(const DWORD*);
    if (IsTheirs(item, group))
        return group ? ((Stock)0x81861960)(item) : ((Stock)0x81861948)(item);
    int r = E_ARG;
    if (group && item[11] != 3) return r;
    const bool title = KeGetCurrentProcessType() == 1;
    for (bool gone = false, again = true; again; ) {        // again: with the index that a scan has made meanwhile
        again = false;
        Index* x = Hold();
        // on a thread of the system the title can end meanwhile, and an index in its memory with it
        int* list = x && (title || Kept(x)) ? (int*)malloc((x->count + 1) * 4) : NULL;
        if (list) {
            const int n = Find(x, item, group, list);
            if (n && !gone) gone = (r = DeleteSongs(x, list, n)) >= 0;
            if (n && gone) again = !Without(x, list, n);
            free(list);
        }
        Release(x);
    }
    // also after an error: some may be gone, or the index is old
    if (title && DashRunning()) LibraryScan();
    else g_musicDeleted = true;
    return r;
}
int LibraryDeleteSong(const DWORD* item)  { return Delete(item, false); }
int LibraryDeleteGroup(const DWORD* item) { return Delete(item, true); }

// ---- editing ----
// "Edit Song Info" and "Edit Album Info". The names go into the file's own tags where those have room for them (FLAC and MP3 with padding,
// tagedit.cpp): that takes a few KB in the place where they are, and never moves the audio. Else, also when the song plays, they go into EDITS.
// Before a byte of a song is changed its old bytes are in UNDO. That file goes when the song has been read again and is right; found by
// a scan, it means that the power went in the middle, and they go back.
#define UNDO       CACHE_FOLDER "\\music.und"
#define UNDO_MAGIC 0x504D5531               // PMU1
struct Undo { DWORD magic, from, length, size; FILETIME time; char path[SCAN_SKIP + 300]; };
struct UndoWork { File f; Undo u; BYTE piece[4096]; };

static bool PutBack()                       // false: UNDO is still there
{
    UndoWork* w = (UndoWork*)malloc(sizeof(UndoWork));
    if (!w) return false;
    File& f = w->f;
    const Undo& u = w->u;
    HANDLE song = INVALID_HANDLE_VALUE;
    f.h = CreateFileA(UNDO, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    bool there = f.h != INVALID_HANDLE_VALUE, done = there || GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
    for (int pass = 0; there && pass < 2; pass++) {
        SetFilePointer(f.h, 0, NULL, FILE_BEGIN);
        f.at = f.have = f.sum = 0;
        f.bad = false;
        Get(f, &w->u, sizeof(Undo));
        if (u.magic != UNDO_MAGIC) break;
        for (DWORD n, got, left = u.length; left && !f.bad && done; left -= n) {
            n = left < sizeof(w->piece) ? left : sizeof(w->piece);
            Get(f, w->piece, n);
            if (pass && (!WriteFile(song, w->piece, n, &got, NULL) || got != n)) done = false;
        }
        if (pass) {
            if (!SetFileTime(song, NULL, NULL, &u.time) || !FlushFileBuffers(song) || f.bad) done = false;      // the same file again, also for the stamps
            break;
        }
        DWORD sum = f.sum, saved = 0;
        Get(f, &saved, 4);
        if (f.bad || saved != sum) break;   // it didn't get done itself: the song wasn't touched yet
        song = CreateFileA(u.path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (song == INVALID_HANDLE_VALUE) {
            done = GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
            break;
        }
        if (GetFileSize(song, NULL) != u.size) break;       // another file
        SetFilePointer(song, u.from, NULL, FILE_BEGIN);
    }
    if (song != INVALID_HANDLE_VALUE) CloseHandle(song);
    if (there) CloseHandle(f.h);
    free(w);
    return done && (!there || DeleteFileA(UNDO));
}
static bool TagsBack()
{
    if (InterlockedCompareExchange(&g_tagLock, 1, 0)) return false;
    const bool ok = PutBack();
    g_tagLock = 0;
    return ok;
}
static bool KeepOld(HANDLE song, const char* path, DWORD from, DWORD length)       // its bytes there into UNDO
{
    UndoWork* w = (UndoWork*)malloc(sizeof(UndoWork));
    if (!w) return false;
    memset(w, 0, sizeof(UndoWork));
    w->f.h = CreateFileA(UNDO, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    bool ok = w->f.h != INVALID_HANDLE_VALUE;
    if (ok) {
        w->u.magic = UNDO_MAGIC;
        w->u.from = from;
        w->u.length = length;
        w->u.size = GetFileSize(song, NULL);
        GetFileTime(song, NULL, NULL, &w->u.time);
        strcpy(w->u.path, path);
        Put(w->f, &w->u, sizeof(Undo));
        SetFilePointer(song, from, NULL, FILE_BEGIN);
        for (DWORD n, got; length && ok; length -= n) {
            n = length < sizeof(w->piece) ? length : sizeof(w->piece);
            ok = ReadFile(song, w->piece, n, &got, NULL) && got == n;
            Put(w->f, w->piece, n);
        }
        if (!Finish(w->f)) ok = false;
        if (!ok) DeleteFileA(UNDO);
    }
    free(w);
    return ok;
}
static bool SameTexts(U16 (*a)[40], const U16 (*b)[40], int* other)
{
    *other = 0;
    for (int i = 0; i < TEXTS; i++) if (wcscmp((const WCHAR*)a[i], (const WCHAR*)b[i])) *other |= 1 << i;
    return !*other;
}
static bool WriteTags(Scan& s, const U16 (*want)[40])       // s.path, s.wide. true: a scan reads these texts from the file
{
    const DWORD disc = ReadSong(s), track = *(DWORD*)(s.song + 972), ms = *(DWORD*)(s.song + 976);
    int set, other;
    bool put = false;
    if (disc == NOFILE) return false;
    if (SameTexts(TextsIn(s), want, &set)) return true;
    for (int i = 0; i < TEXTS; i++) if (set >> i & 1 && !want[i][0]) return false;      // a scan would take the folder's name
    if (!PutBack()) return false;
    HANDLE h = CreateFileA(s.path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);     // alone with it: not while it plays
    if (h == INVALID_HANDLE_VALUE) return false;
    for (DWORD room = 0x10000; room <= 0x100000; room *= 4) {
        BYTE* b = (BYTE*)malloc(room);
        if (!b) break;
        DWORD got = 0, done;
        unsigned from, to;
        SetFilePointer(h, 0, NULL, FILE_BEGIN);
        const int r = ReadFile(h, b, room, &got, NULL) ? EditTags(b, got, want, set, &from, &to) : EDIT_NO;
        if (r == EDIT_DONE && KeepOld(h, s.path, from, to - from)) {
            put = true;
            SetFilePointer(h, from, NULL, FILE_BEGIN);
            WriteFile(h, b + from, to - from, &done, NULL);         // whether that went well is seen below
            FILETIME t;                     // another stamp in any case, also right after the last change: the disk counts in 2 s
            GetFileTime(h, NULL, NULL, &t);
            if ((t.dwLowDateTime += 20000000) < 20000000) t.dwHighDateTime++;
            SetFileTime(h, NULL, NULL, &t);
            FlushFileBuffers(h);
        }
        free(b);
        if (r != EDIT_MORE || got < room) break;
    }
    CloseHandle(h);
    if (!put) return false;
    if (ReadSong(s) == disc && *(DWORD*)(s.song + 972) == track && *(DWORD*)(s.song + 976) == ms && SameTexts(TextsIn(s), want, &other) && DeleteFileA(UNDO)) return true;
    PutBack();
    return false;
}

static DWORD StampAt(const char* path)      // 0: not there
{
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    FindClose(h);
    return StampOf(fd);
}
// A new index with other names for song at, or for album at and its songs. text NULL: only the EDITED songs, as they are
static Index* Remake(const Index* o, int at, bool album, int what, U16* const* text)
{
    Index* x = NewIndex();
    for (int i = 0; x && i < o->count; i++) {
        Song n = o->songs[i];
        U16 t[TEXTS][40];
        char path[300];
        if (!text && !(n.format & EDITED)) continue;
        TextsOf(o, n, t);
        if (text && (album ? n.in[ALBUM] == at : i == at)) {
            int to[3] = { TITLE, PERFORMER, OFGENRE }, set = what;
            if (album) {                    // as 9199 has it in its database: the performer and the genre of the songs that have the album's
                const Group& g = o->groups[ALBUM][at];
                to[0] = OFALBUM;
                to[1] = ALBUMARTIST;
                if (what & 2 && Same(t[PERFORMER], Wide(o, g.artist))) memcpy(t[PERFORMER], text[1], 80);
                if (n.in[GENRE] != (U16)g.genre) set &= ~4;
            }
            for (int k = 0; k < 3; k++) if (set >> k & 1) memcpy(t[to[k]], text[k], 80);
            n.format |= CHOSEN;
        }
        if (!AddSong(x, n, PathOf(o, o->songs[i], path), t)) { Put(x); return NULL; }
    }
    if (x && !Arrange(x)) { Put(x); return NULL; }
    return x;
}
static bool HasGenre(const Index* x, int album, int genre)
{
    int i = genre < 0 ? 0 : x->count;
    while (--i >= 0) if (x->songs[i].in[ALBUM] == album && x->songs[i].in[GENRE] == genre) return true;
    return false;
}
// In place of sub_81861918 (an album) and sub_81861930 (a song). edit: the item, what is to be changed (1 title, 2 artist, 4 genre), the three
// texts, 40 characters each. The texts are those of the page, which goes on with them, and so is the item
static int Edit(const DWORD* edit, bool group)
{
    DWORD* item = (DWORD*)edit[0];
    if (IsTheirs(item, group)) return ((int (*)(const DWORD*))(group ? 0x81861918 : 0x81861930))(edit);
    const int what = edit[1] & 7;
    U16* const* text = (U16* const*)(edit + 2);
    if (group && item[11] != 3) return E_ARG;
    for (int i = 0; i < 3; i++) if (what >> i & 1) {
        U16* t = text[i];
        if (!t) return E_ARG;
        int n = 0;
        while (n < 39 && t[n]) n++;
        while (n && t[n - 1] == ' ') n--;       // tags are read without them
        memset(t + n, 0, 80 - n * 2);           // Remake copies 80 bytes
        if (!n && !i) return E_ARG;         // 9199: a title can't be empty (81891178)
    }
    int r = E_OUTOFMEMORY;
    const bool title = KeGetCurrentProcessType() == 1;
    Index *o = Hold(), *x = NULL, *e = NULL;
    Scan* s = o && (title || Kept(o)) ? (Scan*)malloc(sizeof(Scan)) : NULL;     // as in Delete
    if (s) {
        const int at = group ? GroupOf(o, ALBUM, item + 11) : SongOf(o, (const WCHAR*)(item + 11), 0);
        if (at < 0 || (group && item[13] != GroupCheck(o, ALBUM, at))) r = CHANGED;
        else x = Remake(o, at, group, what, text);
        if (x) {
            int i, j, inTags = 0;
            r = 0;
            for (i = 0; i < o->groupCount[ALBUM]; i++) {        // what the albums had that isn't in their songs
                const Group& g = o->groups[ALBUM][i];
                const bool it = group && i == at;
                j = FindGroup(x, ALBUM, it && what & 1 ? text[0] : Wide(o, g.name), it && what & 2 ? text[1] : Wide(o, g.artist), false);
                if (j < 0) continue;
                Group& to = x->groups[ALBUM][j];
                if (!it) to.gone += g.gone;
                const int of = it && what & 4 ? FindGroup(x, GENRE, text[2], text[2], false) :
                    g.genre < 0 ? -1 : FindGroup(x, GENRE, Wide(o, o->groups[GENRE][g.genre].name), NULL, false);
                if (of != to.genre && HasGenre(x, j, of)) to.genre = of;
            }
            strcpy(s->path, SCAN_ROOT);
            for (i = 0; i < x->count; i++) {
                Song& n = x->songs[i];
                if (!(n.format & CHOSEN)) continue;
                n.format &= ~(CHOSEN | EDITED);
                const Song was = n;
                U16 t[TEXTS][40];
                char path[300];
                TextsOf(x, n, t);
                ToWide(PathOf(x, n, s->path + SCAN_SKIP), s->wide, 260);
                if (StampAt(s->path) != n.stamp) { if (!group) r = CHANGED; continue; }     // another file by now: the scan reads it
                const bool free = !InterlockedCompareExchange(&g_tagLock, 1, 0);
                if (free && WriteTags(*s, t)) inTags++;
                else n.format |= EDITED;
                if (free) g_tagLock = 0;
                n.stamp = StampAt(s->path);
                if (n.in[ALBUM] != NOGROUP) x->groups[ALBUM][n.in[ALBUM]].gone += SongSum(x, was, path) - SongSum(x, n, path);   // for the page behind
            }
            e = Remake(x, 0, false, 0, NULL);
            if (!e) r = E_OUTOFMEMORY;
            else if (!e->count) { DeleteFileA(EDITS); DeleteFileA(EDITS_NEW); }
            else if (!Save(e, 1)) r = HRESULT_FROM_WIN32(ERROR_DISK_FULL);
            LogNotify(0xE8000006, inTags, e ? e->count : 0);        // songs written to now; all that are in EDITS
        }
        if (r >= 0) {
            KeEnterCriticalRegion();
            Index* p = x;
            if (title) InterlockedIncrement(&x->refs);
            else p = Pack(x);
            if (p) {                        // in place of any other: what a scan has found meanwhile the next one finds again
                InterlockedIncrement(&p->refs);
                while (!Publish(p, g_index)) InterlockedIncrement(&p->refs);
                Put(p);
            } else r = E_OUTOFMEMORY;
            KeLeaveCriticalRegion();
            if (title) ToPages();
        }
        if (r >= 0) {
            if (group) {
                const int j = FindGroup(x, ALBUM, what & 1 ? text[0] : Wide(o, o->groups[ALBUM][at].name),
                    what & 2 ? text[1] : Wide(o, o->groups[ALBUM][at].artist), false);
                item[12] = GroupId(x, ALBUM, j);
                item[13] = GroupCheck(x, ALBUM, j);
                item[14] = SongsOf(x, j);
            }
            Save(x);
            g_unsaved = true;               // a scan that is just at that may save the one before behind it
        }
        Put(e);
        Put(x);
        free(s);
    }
    Release(o);
    if (title && DashRunning()) LibraryScan();
    else g_musicDeleted = true;
    return r;
}
int LibraryEditSong(const DWORD* edit)  { return Edit(edit, false); }
int LibraryEditAlbum(const DWORD* edit) { return Edit(edit, true); }
#endif

// sub_8187E868 stores a song in a saved playlist: Hard Drive's own as a record id, those of any other source as they
// are. Ours take the second way, through an object that says it isn't Hard Drive.
static int NotHardDrive(void*) { return -1; }
int LibrarySavePlaylistSong(void* self, void* playlist, const DWORD* song)
{
    static DWORD vt[25];
    static const DWORD* object = vt;
    vt[0x60 / 4] = (DWORD)NotHardDrive;
    bool ours = song && song[0] == 0 && !IsStock(song + 11);
    return ((int (*)(void*, void*, const DWORD*))0x8187E868)(ours ? (void*)&object : self, playlist, song);
}

bool LibraryInstall()
{
    static DWORD vt[28];
    if (*(DWORD*)SOURCE != STOCK_VT) return false;
    memcpy(vt, (const void*)STOCK_VT, sizeof(vt));
    vt[0x10 / 4] = (DWORD)Open;
    vt[0x14 / 4] = (DWORD)Fill664;
    vt[0x1C / 4] = (DWORD)Fill820;
    vt[0x20 / 4] = (DWORD)Fill984;
    vt[0x2C / 4] = (DWORD)Close;
    vt[0x30 / 4] = (DWORD)Info;
    vt[0x34 / 4] = (DWORD)Stream;
    __sync();
    *(volatile DWORD*)SOURCE = (DWORD)vt;
    return true;
}
