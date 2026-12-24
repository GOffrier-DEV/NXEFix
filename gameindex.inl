// The index of the game folders. Included by packages.cpp, whose reader for xex files it uses.
// HDD:\Games\<game>\default.xex, or one level deeper: HDD:\Games\<any group>\<game>\default.xex (a FATX folder gets very slow above some
// thousand entries). Original Xbox games have a default.xbe instead; they may also be in a folder of their own, HDD:\Xbox1 or HDD:\Xbox.
// HDD:\NXEfix\games.idx is the index, games.icn has the pictures one after the other. Both are only a cache: whatever
// doesn't check out is made again. Everything here is the dash's memory; nothing of it is left while a game runs. The game folders are only read.
#include "games.h"
#include "music.h"                          // DashRunning

#ifndef GAMES_FILES
#define GAMES_FILES ROOT "NXEfix\\"
#define GAMES_ROOT  ROOT "Games"
#endif
#define GAMES_MOST  50000
#define GAMES_MAGIC 0x50474936              // PGI6
#define ICON_MAGIC  0x50494333              // PIC3
struct GamesHead { DWORD magic, count, textSize, iconEnd, root, sum; };
struct IconHead { DWORD magic, id, length, sum; };       // sum: begins with the stamp of the default.xex it is from

static char g_gamesRoot[80];                // PrsmP:\Games. Outlives the dash: a launch in a game needs it
static char g_xboxRoot[80];                 // the folder for original Xbox games, or empty
static char g_homeRoot[80];                 // the one for homebrew: folders, or single .xex files of any name
static GameIndex* volatile g_index;
static volatile LONG g_indexLock;
static volatile bool g_loaded, g_home;
static CRITICAL_SECTION g_iconFile;         // games.icn and g_iconEnd
static DWORD g_iconEnd;
static HANDLE g_iconWanted;                 // event
static volatile LONG g_gamesRun;            // GamesStart was here for this dash
static volatile bool g_packsLater;          // for the next dash: hidden games it shows again need their packages, and so do those that couldn't be written

static void IndexLock()   { while (InterlockedCompareExchange(&g_indexLock, 1, 0)) Sleep(1); }
static void IndexUnlock() { InterlockedExchange(&g_indexLock, 0); }
void GamesPut(GameIndex* x)
{
    if (!x || InterlockedDecrement(&x->refs)) return;
    free(x->games);
    free(x->text);
    free(x);
}
GameIndex* GamesGrab()
{
    if (!DashRunning()) return NULL;
    IndexLock();
    GameIndex* x = g_index;
    if (x) InterlockedIncrement(&x->refs);
    IndexUnlock();
    return x;
}
static GameIndex* NewGames(int count, DWORD text)
{
    GameIndex* x = (GameIndex*)malloc(sizeof(GameIndex));
    if (!x) return NULL;
    memset(x, 0, sizeof(*x));
    x->refs = 1;
    x->games = (GameRec*)malloc(count * sizeof(GameRec) + 1);
    x->text = (char*)malloc(text + 1);
    if (!x->games || !x->text) { GamesPut(x); return NULL; }
    return x;
}
GameRec* GamesFind(GameIndex* x, DWORD id)
{
    for (int i = 0; x && i < x->count; i++) if (x->games[i].id == id) return &x->games[i];
    return NULL;
}
void GamesHide(DWORD id)
{
    IndexLock();                            // a scan may be putting a new index in its place
    GameRec* g = GamesFind(g_index, id);
    if (g) { g->hidden = 1; g_packsLater = true; }
    IndexUnlock();
}
static DWORD Sum(DWORD h, const void* p, DWORD size)
{
    const BYTE* b = (const BYTE*)p;
    DWORD v;
    for (; size >= 4; size -= 4, b += 4) { memcpy(&v, b, 4); h = (h ^ v) * 0x01000193; h ^= h >> 15; }
    while (size--) h = (h ^ *b++) * 0x01000193;
    return h;
}

// ---- the saved index ----
static bool PutBytes(HANDLE f, const void* p, DWORD size)
{
    DWORD done;
    return !size || (WriteFile(f, p, size, &done, NULL) && done == size);
}
static bool GetBytes(HANDLE f, void* p, DWORD size)
{
    DWORD done;
    return !size || (ReadFile(f, p, size, &done, NULL) && done == size);
}
static DWORD SumGames(const GamesHead& h, const GameIndex* x)
{
    return Sum(Sum(Sum(0x811C9DC6, &h, 20), x->games, h.count * sizeof(GameRec)), x->text, h.textSize);
}
static bool SaveGames(const GameIndex* x)
{
    char at[100], to[100];
    Cat(Cat(at, GAMES_FILES), "games.new");
    Cat(Cat(to, GAMES_FILES), "games.idx");
    CreateDirectoryA(ROOT "NXEfix", NULL);
    HANDLE f = CreateFileA(at, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    GamesHead h = { GAMES_MAGIC, x->count, x->textSize, 0, Fnv(g_gamesRoot), 0 };
    EnterCriticalSection(&g_iconFile);      // no picture may be written between iconEnd and the records
    h.iconEnd = g_iconEnd;
    h.sum = SumGames(h, x);
    bool ok = PutBytes(f, &h, sizeof(h)) && PutBytes(f, x->games, x->count * sizeof(GameRec)) && PutBytes(f, x->text, x->textSize);
    for (DWORD sum; ok && (sum = SumGames(h, x)) != h.sum; ) {      // a game was deleted in the dash meanwhile
        h.sum = sum;
        ok = SetFilePointer(f, 0, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER && PutBytes(f, &h, sizeof(h)) && PutBytes(f, x->games, x->count * sizeof(GameRec));
    }
    LeaveCriticalSection(&g_iconFile);
    ok = FlushFileBuffers(f) && ok;
    CloseHandle(f);
    if (!ok) { DeleteFileA(at); return false; }
    DeleteFileA(to);                        // ended here: LoadGames takes games.new
    return MoveFileA(at, to) != 0;
}
static GameIndex* LoadFrom(const char* name)
{
    char at[100];
    Cat(Cat(at, GAMES_FILES), name);
    HANDLE f = CreateFileA(at, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    GamesHead h;
    GameIndex* x = NULL;
    if (GetBytes(f, &h, sizeof(h)) && h.magic == GAMES_MAGIC && h.root == Fnv(g_gamesRoot) && h.count <= GAMES_MOST && h.textSize <= GAMES_MOST * 160 &&
        GetFileSize(f, NULL) == sizeof(h) + h.count * sizeof(GameRec) + h.textSize && (x = NewGames(h.count, h.textSize)) != NULL) {
        bool ok = GetBytes(f, x->games, h.count * sizeof(GameRec)) && GetBytes(f, x->text, h.textSize) &&
            h.sum == SumGames(h, x) &&
            (!h.textSize || !x->text[h.textSize - 1]);
        for (DWORD i = 0; ok && i < h.count; i++) {
            ok = x->games[i].path < h.textSize && x->games[i].iconLength <= THUMB_MAX;
            x->games[i].hidden = 0;
        }
        x->count = h.count;
        x->textSize = h.textSize;
        if (ok) g_iconEnd = h.iconEnd;
        else { GamesPut(x); x = NULL; }
    }
    CloseHandle(f);
    return x;
}
static __forceinline GameIndex* LoadGames()
{
    GameIndex* x = LoadFrom("games.idx");
    if (x || (x = LoadFrom("games.new")) == NULL) return x;
    char at[100], to[100];                  // the next SaveGames writes over games.new
    Cat(Cat(at, GAMES_FILES), "games.new");
    Cat(Cat(to, GAMES_FILES), "games.idx");
    DeleteFileA(to);
    MoveFileA(at, to);
    return x;
}

#include "homebrew.inl"

// ---- pictures ----
static HANDLE OpenIcons(bool write)
{
    char at[100];
    Cat(Cat(at, GAMES_FILES), "games.icn");
    return CreateFileA(at, write ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, write ? OPEN_ALWAYS : OPEN_EXISTING, 0, NULL);
}
static bool ReadIconHead(HANDLE f, DWORD at, DWORD size, IconHead& h)
{
    return at + sizeof(h) <= size && ReadAt(f, at, (BYTE*)&h, sizeof(h)) && h.magic == ICON_MAGIC && h.length <= THUMB_MAX &&
        ((h.length + 15) & ~15) <= size - at - sizeof(h);
}
static int __cdecl ById(const void* a, const void* b)
{
    DWORD x = (*(GameRec* const*)a)->id, y = (*(GameRec* const*)b)->id;
    return x < y ? -1 : x > y;
}
static void HeapSort(void** v, int n, int (__cdecl* order)(const void*, const void*))       // no recursion, no memory
{
    for (int start = n / 2, end = n; end > 1; ) {
        void* t;
        if (start) t = v[--start];
        else { t = v[--end]; v[end] = v[0]; }
        int at = start;
        for (int child; (child = 2 * at + 1) < end; at = child) {
            if (child + 1 < end && order(&v[child], &v[child + 1]) < 0) child++;
            if (order(&t, &v[child]) >= 0) break;
            v[at] = v[child];
        }
        v[at] = t;
    }
}
static void CutIcons(HANDLE f)              // nothing behind g_iconEnd is of any use
{
    if (GetFileSize(f, NULL) > g_iconEnd && SetFilePointer(f, g_iconEnd, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER) SetEndOfFile(f);
}
// The pictures written after the index was saved; and nothing may point behind the file's end
static __forceinline void CheckIcons(GameIndex* x)
{
    HANDLE f = OpenIcons(false);
    DWORD size = f == INVALID_HANDLE_VALUE ? 0 : GetFileSize(f, NULL);
    int i;
    bool all = size == INVALID_FILE_SIZE || size < g_iconEnd;
    for (i = 0; i < x->count; i++) {
        GameRec& g = x->games[i];
        if (g.icon > 1 && (all || g.icon + g.iconLength > g_iconEnd)) g.icon = 0;
    }
    if (all) g_iconEnd = 0;
    GameRec** ids = !all && g_iconEnd < size ? (GameRec**)malloc((x->count + 1) * sizeof(GameRec*)) : NULL;
    if (ids) {
        IconHead h;
        for (i = 0; i < x->count; i++) ids[i] = &x->games[i];
        HeapSort((void**)ids, x->count, ById);
        while (ReadIconHead(f, g_iconEnd, size, h)) {
            int low = 0, high = x->count;
            while (low < high) { int m = (low + high) / 2; if (ids[m]->id < h.id) low = m + 1; else high = m; }
            if (low < x->count && ids[low]->id == h.id && (h.length || h.sum == ids[low]->stamp)) {      // ReadIcon looks at the others' sums
                if (h.length) { ids[low]->iconLength = (WORD)h.length; ids[low]->icon = g_iconEnd + sizeof(h); }
                else ids[low]->icon = 1;
            }
            g_iconEnd += sizeof(h) + ((h.length + 15) & ~15);
        }
        free(ids);
    }
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
}
static void GamePath(char* path, const GameIndex* x, const GameRec* g)
{
    const char* name = x->text + g->path;
    if (name[0] == '/') { Cat(Cat(Cat(path, g_homeRoot), "\\"), name + 1); return; }
    char* p = name[0] == '\\' ? Cat(path, g_xboxRoot) : Cat(Cat(path, g_gamesRoot), "\\");
    Cat(Cat(p, name), g->disc == ORIGINAL ? "\\default.xbe" : "\\default.xex");
}
// out of the xex into games.icn; icon: THUMB_MAX bytes, zeroed behind the picture. length: of what is there, also when it can't be saved
static bool AddIcon(GameIndex* x, GameRec* g, BYTE* icon, DWORD* length)
{
    char path[300];
    Xex xex;
    *length = 0;
    GamePath(path, x, g);
    memset(icon, 0, THUMB_MAX);
    bool opened = OpenXex(path, xex);
    if (opened) *length = TitleIcon(xex, icon);
    CloseXex(xex);
    if (!opened || xex.failed) { *length = 0; return false; }       // busy, gone or not readable now: another time
    if (!*length && g->disc == HOMEBREW) return false;  // none in it: AskUnity
    return PutIcon(g, icon, *length);
}
static bool PutIcon(GameRec* g, const BYTE* icon, DWORD length)     // icon: zeroed behind the picture
{
    IconHead h = { ICON_MAGIC, g->id, length, 0 };
    h.sum = Sum(g->stamp, icon, h.length);
    DWORD whole = (h.length + 15) & ~15;
    EnterCriticalSection(&g_iconFile);
    HANDLE f = OpenIcons(true);
    // the header last: a picture that was cut off is not there
    bool ok = f != INVALID_HANDLE_VALUE && g_iconEnd < 0x7F000000 &&
        SetFilePointer(f, g_iconEnd + sizeof(h), NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER && PutBytes(f, icon, whole) &&
        SetFilePointer(f, g_iconEnd, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER && PutBytes(f, &h, sizeof(h));
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (ok) {
        g->iconLength = (WORD)h.length;
        __sync();
        g->icon = h.length ? g_iconEnd + sizeof(h) : 1;
        g_iconEnd += sizeof(h) + whole;
    }
    LeaveCriticalSection(&g_iconFile);
    return ok;
}
static bool ReadIcon(GameRec* g, BYTE* to)
{
    IconHead h;
    EnterCriticalSection(&g_iconFile);                  // PackIcons may be moving it
    DWORD at = g->icon;
    HANDLE f = OpenIcons(false);
    bool ok = f != INVALID_HANDLE_VALUE && ReadIconHead(f, at - sizeof(h), GetFileSize(f, NULL), h) && h.id == g->id && h.length == g->iconLength &&
        ReadAt(f, at, to, h.length) && Sum(g->stamp, to, h.length) == h.sum;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (!ok) g->icon = 0;                               // made again
    LeaveCriticalSection(&g_iconFile);
    return ok;
}
// false: another time. to: THUMB_MAX bytes, length 0: it has none
static bool GetIcon(GameIndex* x, GameRec* g, BYTE* to, DWORD* length)
{
    *length = 0;
    if (g->icon > 1 && ReadIcon(g, to)) { *length = g->iconLength; return true; }
    return g->icon == 1 || AddIcon(x, g, to, length);
}
static int __cdecl ByPlace(const void* a, const void* b)
{
    DWORD x = (*(GameRec* const*)a)->icon, y = (*(GameRec* const*)b)->icon;
    return x < y ? -1 : x > y;
}
static void MoveIcon(HANDLE f, GameRec* g, DWORD& to, BYTE* room)       // to its new place further in front
{
    IconHead h;
    DWORD from = g->icon - sizeof(h), whole;
    if (g->icon < 2 || from < to) return;               // none any more
    if (!ReadIconHead(f, from, g_iconEnd, h) || h.id != g->id || h.length != g->iconLength) { g->icon = 0; return; }
    whole = (h.length + 15) & ~15;
    if (from != to) {
        if (!ReadAt(f, from + sizeof(h), room, whole) || Sum(g->stamp, room, h.length) != h.sum ||
            SetFilePointer(f, to + sizeof(h), NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER || !PutBytes(f, room, whole) ||
            SetFilePointer(f, to, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER || !PutBytes(f, &h, sizeof(h))) { g->icon = 0; return; }
        g->icon = to + sizeof(h);
    }
    to += sizeof(h) + whole;
}
// The pictures of games that are gone leave gaps: the others move up and the file gets shorter. A game may end this at any point. The saved
// index has the old places then, and a picture that isn't where it says is made again (ReadIcon looks at the id and the sum)
static __forceinline bool PackIcons(GameIndex* x, BYTE* room)         // room: THUMB_MAX
{
    DWORD used = 0, end = g_iconEnd, to = 0;
    int i, n = 0;
    for (i = 0; i < x->count; i++) if (x->games[i].icon > 1) { used += sizeof(IconHead) + ((x->games[i].iconLength + 15) & ~15); n++; }
    if (end < used + 0x40000 || end - used < used / 8) return false;
    GameRec** v = (GameRec**)malloc((x->count + 1) * sizeof(GameRec*));
    HANDLE f = v ? OpenIcons(true) : INVALID_HANDLE_VALUE;
    if (f != INVALID_HANDLE_VALUE) {
        for (n = i = 0; i < x->count; i++) if (x->games[i].icon > 1 && x->games[i].icon < end) v[n++] = &x->games[i];
        HeapSort((void**)v, n, ByPlace);
        for (i = 0; i < n; i++) {
            EnterCriticalSection(&g_iconFile);
            MoveIcon(f, v[i], to, room);
            LeaveCriticalSection(&g_iconFile);
            if (!(i & 15)) Sleep(1);
        }
        EnterCriticalSection(&g_iconFile);              // and those that were added meanwhile
        for (n = i = 0; i < x->count; i++) if (x->games[i].icon > end) v[n++] = &x->games[i];
        HeapSort((void**)v, n, ByPlace);
        for (i = 0; i < n; i++) MoveIcon(f, v[i], to, room);
        g_iconEnd = to;                                 // the file is cut when the index is saved
        LeaveCriticalSection(&g_iconFile);
        CloseHandle(f);
        LogNotify(0xE1000006, end, to);                 // bytes before, now
    }
    free(v);
    return f != INVALID_HANDLE_VALUE;
}

// The rows on screen ask for their pictures as they come into view; the latest ones are kept
#define ICONS 128
enum { ICON_FREE, ICON_WANTED, ICON_READY, ICON_NONE };
struct IconSlot { volatile DWORD id, state, used, tried, from, stamp; volatile bool again; WCHAR url[32]; };    // again: none, but that may change. from: g_version
static IconSlot* g_icons;
static BYTE* g_iconData;                                // THUMB_MAX for each
static volatile DWORD g_iconMissed;                     // when a row last went without its picture
static volatile bool g_iconLate;
static volatile DWORD g_version;                        // of the index
static WCHAR* HexW(WCHAR* p, DWORD v)
{
    int shift = 28;
    while (shift && !(v >> shift)) shift -= 4;
    for (; shift >= 0; shift -= 4) *p++ = kHex[(v >> shift) & 15];
    return p;
}
const WCHAR* GameIcon(DWORD id)                         // the dash's thread
{
    int i, oldest = -1;
    DWORD now = GetTickCount();
    if (!g_iconWanted) return NULL;
    if (!g_iconData && !(g_iconData = malloc(ICONS * THUMB_MAX))) return NULL;
    for (i = 0; i < ICONS && (g_icons[i].state == ICON_FREE || g_icons[i].id != id); i++)
        if (g_icons[i].state != ICON_WANTED && (oldest < 0 || now - g_icons[i].used > now - g_icons[oldest].used)) oldest = i;
    if (i == ICONS) {
        if (oldest < 0) return NULL;
        i = oldest;
        g_icons[i].state = ICON_FREE;
        g_icons[i].id = id;
        __sync();
        g_icons[i].state = ICON_WANTED;
        SetEvent(g_iconWanted);
    }
    IconSlot& s = g_icons[i];
    s.used = now;
    if (s.state != ICON_WANTED && (s.from != g_version || (s.state == ICON_NONE && s.again && now - s.tried > 5000))) {
        GameIndex* x = GamesGrab();         // another default.xex in its folder: another picture
        const GameRec* g = GamesFind(x, id);
        s.from = g_version;
        if ((s.state == ICON_NONE && s.again) || (g && g->stamp != s.stamp)) { s.state = ICON_WANTED; SetEvent(g_iconWanted); }
        GamesPut(x);
    }
    // a picture that is in games.icn takes one read. One that has to come out of the xex isn't waited for
    if (s.state == ICON_WANTED && now - g_iconMissed > 1000) while (s.state == ICON_WANTED && GetTickCount() - now < 40) Sleep(1);
    if (s.state == ICON_WANTED) { g_iconMissed = now; g_iconLate = true; }
    if (s.state != ICON_READY) return NULL;
    __lwsync();                         // the picture and its locator were written before
    return s.url;
}
// Games that come or go by FTP while the dash runs: once nothing has happened for some seconds the folders are looked through again. Known games
// aren't opened for that. Also when a game that was to be started has gone
static volatile LONG g_scans;                           // a scan is on its way
static volatile bool g_rescan, g_scanning;
static struct { DWORD sum, gone, since; bool wait; } g_ftp;
static bool RunThread(LPTHREAD_START_ROUTINE run, int core);
static DWORD WINAPI RescanThread(LPVOID);
static void LookTick();                                 // folderwatch.inl
static void WatchGames()                                // every 2 s; memory only
{
    LookTick();
    if (g_musicDeleted) { g_musicDeleted = false; LibraryScan(); }     // confirms and saves what Delete did to the index
    FtpXfer x[FTP_RECENT];
    DWORD sum = 0, now = GetTickCount();
    for (int i = 0, n = FtpRecent(x); i < n; i++) if (x[i].store) {
        sum = Sum(sum + 1, x[i].name, sizeof(x[i].name));
        sum = Sum(sum + x[i].done, &x[i].bytes, sizeof(x[i].bytes));
    }
    if (sum != g_ftp.sum) { if (sum) g_ftp.wait = true; g_ftp.sum = sum; g_ftp.since = now; }     // 0: downloads took the places of the uploads
    const DWORD gone = FtpGone();
    if (gone != g_ftp.gone) { g_ftp.gone = gone; g_ftp.since = now; g_ftp.wait = true; }
    if (g_ftp.wait && now - g_ftp.since > 5000) { g_ftp.wait = false; g_rescan = true; }
    // the packages once for many uploads, and after home. If the title ends before that, the next dash does it
    if (g_packsOld && g_index && g_home && !g_making && !g_scanning && !g_rescan && !g_ftp.wait && now - g_ftp.since > 15000) RunThread(MakePackages, 5);
    if (!g_rescan || !g_loaded || InterlockedCompareExchange(&g_scans, 1, 0)) return;       // when that one is done; TendGames makes way
    g_rescan = false;
    if (!RunThread(RescanThread, 5)) g_scans = 0;
}
static DWORD WINAPI IconThread(LPVOID)
{
    for (;;) {
        if (WaitForSingleObject(g_iconWanted, 2000) == WAIT_TIMEOUT) { WatchGames(); continue; }
        for (bool any = true; any; ) {
            any = false;
            for (int i = 0; i < ICONS; i++) {
                IconSlot& s = g_icons[i];
                if (s.state != ICON_WANTED) continue;
                __lwsync();             // its id was written before
                any = true;
                BYTE* data = g_iconData + i * THUMB_MAX;
                DWORD id = s.id, length = 0;
                s.from = g_version;
                GameIndex* x = GamesGrab();
                GameRec* g = GamesFind(x, id);
                if (g) GetIcon(x, g, data, &length);
                s.again = !g || g->icon != 1;           // not in the index yet, or its file is in use
                s.stamp = g ? g->stamp : 0;
                s.tried = GetTickCount();
                GamesPut(x);
                if (length) {
                    WCHAR* p = s.url;
                    for (const char* t = "memory://"; *t; ) *p++ = *t++;
                    p = HexW(p, (DWORD)data);
                    *p++ = ',';
                    *HexW(p, length) = 0;
                }
                __sync();
                s.state = length ? ICON_READY : ICON_NONE;
            }
        }
        if (g_iconLate) { g_iconLate = false; GamesIconLate(); }
    }
}

// ---- scanning ----
struct NewGame { GameRec g; bool in; };
struct GameScan {
    GameIndex* old;
    int *table, *ids;                       // old's games by path hash: index + 1, 0 free. ids: all ids that are taken, new ones too
    DWORD mask;
    BYTE* seen;                             // old's games: 1 still there, 2 made anew
    GameRec* made;                          // new ones
    char* text;
    int count, room, kept;
    DWORD used, textRoom;
    bool failed, broken;                    // no memory; a folder couldn't be read to its end
    DWORD next, step;                       // when what is there so far is shown and saved
};
static bool GrowPages(void** p, DWORD* room, DWORD need, DWORD size)
{
    if (need <= *room) return true;
    DWORD n = *room ? *room * 2 : 1024;
    while (n < need) n *= 2;
    void* q = malloc(n * size);
    if (!q) return false;
    if (*p) { memcpy(q, *p, *room * size); free(*p); }
    *p = q;
    *room = n;
    return true;
}
static int __cdecl ByTitle(const void* a, const void* b)
{
    const GameRec *x = *(GameRec* const*)a, *y = *(GameRec* const*)b;
    return x->title != y->title ? (x->title < y->title ? -1 : 1) : x->id < y->id ? -1 : x->id > y->id;
}
// A scan starts from the index as it was. What is in use by now knows more: new pictures, games deleted in the dash
static void KeepState(GameIndex* x, const GameIndex* now)
{
    for (int i = 0, k = 0; now && i < x->count && k < now->count; ) {
        GameRec* g = &x->games[i];
        const GameRec* h = &now->games[k];
        int order = ByTitle(&g, &h);
        if (!order && g->stamp == h->stamp) { g->icon = h->icon; g->iconLength = h->iconLength; g->hidden = h->hidden; }
        if (order <= 0) i++;
        if (order >= 0) k++;
    }
}
static GameIndex* BuildGames(const GameScan& s, bool all)      // all: old ones that weren't come across yet stay
{
    int i, n = 0, old = s.old ? s.old->count : 0;
    DWORD text = s.used;
    for (i = 0; i < old; i++) if (s.seen[i] < 2 && (all || s.seen[i])) { n++; text += (DWORD)strlen(s.old->text + s.old->games[i].path) + 1; }
    n += s.count;
    if (n > GAMES_MOST) n = GAMES_MOST;
    GameRec** v = (GameRec**)malloc((old + s.count + 1) * sizeof(GameRec*));
    GameIndex* x = v ? NewGames(n, text) : NULL;
    if (x) {
        int k = 0;
        for (i = 0; i < old && k < n; i++) if (s.seen[i] < 2 && (all || s.seen[i])) v[k++] = &s.old->games[i];
        for (i = 0; i < s.count && k < n; i++) v[k++] = &s.made[i];
        HeapSort((void**)v, n, ByTitle);
        EnterCriticalSection(&g_iconFile);  // a picture's length and place belong together
        for (i = 0; i < n; i++) {
            const char* from = (v[i] >= s.made && v[i] < s.made + s.count ? s.text : s.old->text) + v[i]->path;
            x->games[i] = *v[i];
            x->games[i].path = x->textSize;
            x->textSize += (DWORD)(Cat(x->text + x->textSize, from) - (x->text + x->textSize)) + 1;
        }
        x->count = n;
        GameIndex* now = GamesGrab();
        if (now != s.old) KeepState(x, now);
        LeaveCriticalSection(&g_iconFile);
        GamesPut(now);
    }
    free(v);
    return x;
}
static void PublishGames(GameIndex* x)
{
    EnterCriticalSection(&g_iconFile);
    IndexLock();
    GameIndex* old = g_index;
    KeepState(x, old);
    g_index = x;
    g_version++;
    IndexUnlock();
    LeaveCriticalSection(&g_iconFile);
    GamesPut(old);
}
static void Checkpoint(GameScan& s, bool end)
{
    GameIndex* x = BuildGames(s, !end || s.broken);
    if (!x) return;
    g_packsOld = true;
    SaveGames(x);
    LogNotify(0xE1000003, x->count, end);
    PublishGames(x);
    g_packsOld = true;                      // again: a run may just have begun with the old one
    GamesChanged();
    GamesIconLate();                        // the same games may have other pictures
}
static DWORD Stamp(DWORD size, const FILETIME& t) { return (size ^ t.dwLowDateTime ^ t.dwHighDateTime) | 1; }
static DWORD Stamp(const char* path)        // of a file; 0: it isn't there
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    SetLastError(ERROR_FILE_NOT_FOUND);     // for a folder of that name
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return 0;
    return Stamp(a.nFileSizeLow, a.ftLastWriteTime);
}
static bool Taken(GameScan& s, DWORD id)    // also takes it
{
    DWORD at = (id * 0x9E3779B1) >> 7 & s.mask;
    while (s.ids[at]) { if (s.ids[at] == (int)id) return true; at = (at + 1) & s.mask; }
    s.ids[at] = id;
    return false;
}
static __forceinline int FindGame(const GameScan& s, const char* path, DWORD hash)
{
    for (DWORD at = hash & s.mask; s.table[at]; at = (at + 1) & s.mask)
        if (!strcmp(s.old->text + s.old->games[s.table[at] - 1].path, path)) return s.table[at] - 1;
    return -1;
}
// full: g_gamesRoot\path, end: behind it. False: neither a default.xex nor a default.xbe in it
static bool TitleUsed(const GameScan& s, DWORD title)      // by something that is there. The new one is s.made's last
{
    for (int i = 0; i < s.count - 1; i++) if (s.made[i].title == title) return true;
    for (int i = 0; s.old && i < s.old->count; i++) if (s.seen[i] < 2 && s.old->games[i].title == title) return true;
    return !title;
}
// file: full is the program itself
static bool AddGame(GameScan& s, char* full, const char* path, char* end, const FILETIME& created, bool file = false)
{
    ULONGLONG when = ((ULONGLONG)created.dwHighDateTime << 32) | created.dwLowDateTime;
    DWORD hash = Fnv(path), id;
    int was = s.old ? FindGame(s, path, hash) : -1;
    if (was >= 0 && (s.seen[was] || s.old->games[was].created == when)) { if (!s.seen[was]) { s.seen[was] = 1; s.kept++; } return true; }
    Xex x;
    FILETIME t;
    bool ok;
    DWORD error, stamp;
    for (int k = 0; k < 2 - file; k++) {
        if (!file) Cat(end, k ? "\\default.xbe" : "\\default.xex");
        ok = OpenXex(full, x);              // one search through the folder for both; FATX has one source for times and sizes (800D23A0)
        error = GetLastError();
        stamp = x.file != INVALID_HANDLE_VALUE && GetFileTime(x.file, NULL, NULL, &t) ? Stamp(GetFileSize(x.file, NULL), t) : 0;
        CloseXex(x);
        if (!stamp && (x.file != INVALID_HANDLE_VALUE || (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND))) { stamp = Stamp(full); error = GetLastError(); }
        if (stamp || (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)) break;
    }
    DWORD title = x.titleId, media = x.mediaId;
    BYTE disc = x.disc;
    const bool own = x.resVa != 0;
    if (!stamp) {
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) s.broken = true;
        *end = 0;
        return false;
    }
    if (disc == MAYBE && path[0] == '/') disc = HOMEBREW;               // whoever put it there knows
    if (s.kept + s.count >= GAMES_MOST) { *end = 0; return true; }
    *end = 0;
    if (!ok) {                              // damaged, or not for this console
        if (was >= 0 && !s.seen[was] && x.file == INVALID_HANDLE_VALUE) { s.seen[was] = 1; s.kept++; }      // or in use, by FTP: the next scan sees
        return true;
    }
    DWORD length = (DWORD)strlen(path) + 1;
    if (!GrowPages((void**)&s.made, (DWORD*)&s.room, s.count + 1, sizeof(GameRec)) || !GrowPages((void**)&s.text, &s.textRoom, s.used + length, 1)) { s.failed = true; return true; }
    if (was >= 0) { id = s.old->games[was].id; s.seen[was] = 2; }       // another game in a folder of the same name
    else { id = hash ? hash : 1; while (Taken(s, id)) if (!++id) id = 1; }
    GameRec& g = s.made[s.count++];
    memset(&g, 0, sizeof(g));
    g.id = id;
    // 48800000: H and a second letter no publisher has
    g.title = disc != HOMEBREW || (own && !TitleUsed(s, title)) ? title : 0x48800000 | (id & 0x7FFFFF);
    g.media = disc == HOMEBREW ? title : media;
    g.disc = disc;
    g.created = when;
    g.stamp = stamp;
    g.path = s.used;
    memcpy(s.text + s.used, path, length);
    s.used += length;
    // the first scan of a large library takes minutes, and a game may be started at any moment
    if (GetTickCount() - s.next < 0x80000000) { Checkpoint(s, false); s.step *= 2; s.next = GetTickCount() + s.step; }
    return true;
}
static void ScanFolder(GameScan& s, char* full, char* path, char* end, bool groups)     // end: where names go in full; path: what follows g_gamesRoot
{
    WIN32_FIND_DATAA fd;
    Cat(end, "*");
    HANDLE h = FindFirstFileA(full, &fd);
    DWORD error = GetLastError();
    if (h != INVALID_HANDLE_VALUE) {
        do {
            DWORD n = (DWORD)strlen(fd.cFileName);
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.' || n > 70) continue;
            memcpy(end, fd.cFileName, n + 1);
            if (!AddGame(s, full, path, end + n, fd.ftCreationTime) && groups) {
                end[n] = '\\';
                ScanFolder(s, full, path, end + n + 1, false);
            }
        } while (!s.failed && FindNextFileA(h, &fd));
        error = GetLastError();
        FindClose(h);
    }
    if (error != ERROR_NO_MORE_FILES && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) s.broken = true;
}
static bool IsXex(const WIN32_FIND_DATAA& fd)
{
    const DWORD n = (DWORD)strlen(fd.cFileName);
    return !(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.' && n > 4 && n <= 70 && !_stricmp(fd.cFileName + n - 4, ".xex");
}
// The program in a folder: default.xex, the one named as the folder, or the first that is one. end: behind the folder, the name goes there
static bool PickXex(char* full, char* end, const char* folder)
{
    WIN32_FIND_DATAA fd;
    char name[72];                          // as the disk has it: the id is made from it
    int rank = 0;
    Cat(end, "\\*");
    HANDLE h = FindFirstFileA(full, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    do {
        if (!IsXex(fd)) continue;
        const int n = (int)strlen(folder);
        int is = !_stricmp(fd.cFileName, "default.xex") ? 3 : !_strnicmp(fd.cFileName, folder, n) && !_stricmp(fd.cFileName + n, ".xex") ? 2 : 0;
        if (!is && !rank) {
            Xex x;
            Cat(end + 1, fd.cFileName);
            is = OpenXex(full, x);
            CloseXex(x);
        }
        if (is > rank) { rank = is; Cat(name, fd.cFileName); }
    } while (rank < 3 && FindNextFileA(h, &fd));
    FindClose(h);
    if (rank) Cat(end + 1, name);
    return rank != 0;
}
static __forceinline void ScanHomebrew(GameScan& s, char* full)
{
    WIN32_FIND_DATAA fd;
    char path[160];
    char* end = Cat(Cat(full, g_homeRoot), "\\");
    Cat(end, "*");
    HANDLE h = FindFirstFileA(full, &fd);
    DWORD error = GetLastError();
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const DWORD n = (DWORD)strlen(fd.cFileName);
            const bool folder = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (fd.cFileName[0] == '.' || n > 70 || (!folder && !IsXex(fd))) continue;
            char* to = Cat(end, fd.cFileName);
            if (folder && !PickXex(full, to, fd.cFileName)) continue;
            path[0] = '/';
            Cat(path + 1, end);
            AddGame(s, full, path, end + strlen(end), fd.ftCreationTime, true);
        } while (!s.failed && FindNextFileA(h, &fd));
        error = GetLastError();
        FindClose(h);
    }
    if (error != ERROR_NO_MORE_FILES && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) s.broken = true;
}
// Which file has this id, while a game runs and there is no index. path: 300
static __forceinline bool FindHomebrew(char* path, DWORD want)
{
    WIN32_FIND_DATAA fd, in;
    char name[160] = "/";
    bool found = false;
    char* end = Cat(Cat(path, g_homeRoot), "\\");
    Cat(end, "*");
    HANDLE h = FindFirstFileA(path, &fd), k;
    if (h == INVALID_HANDLE_VALUE) return false;
    do {
        if (fd.cFileName[0] == '.' || strlen(fd.cFileName) > 70) continue;
        char* to = Cat(name + 1, fd.cFileName);
        if (IsXex(fd)) { found = Fnv(name) == want; continue; }
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        Cat(Cat(end, fd.cFileName), "\\*");
        k = FindFirstFileA(path, &in);
        if (k == INVALID_HANDLE_VALUE) continue;
        do if (IsXex(in)) { Cat(Cat(to, "\\"), in.cFileName); found = Fnv(name) == want; } while (!found && FindNextFileA(k, &in));
        FindClose(k);
    } while (!found && FindNextFileA(h, &fd));
    FindClose(h);
    if (found) Cat(end, name + 1);
    return found;
}
static bool ScanGames()                     // true: something changed
{
    GameScan s;
    char full[300];
    bool changed = false;
    DWORD start = GetTickCount(), n = 4096;
    g_scanning = true;
    memset(&s, 0, sizeof(s));
    s.old = GamesGrab();
    while (n < GAMES_MOST * 3u) n *= 2;     // old and new ids
    s.mask = n - 1;
    s.table = (int*)malloc(n * 4);
    s.ids = (int*)malloc(n * 4);
    s.seen = malloc((s.old ? s.old->count : 0) + 1);
    s.step = 5000;
    s.next = start + s.step;
    if (s.table && s.ids && s.seen) {
        for (int i = 0; s.old && i < s.old->count; i++) {
            DWORD at = Fnv(s.old->text + s.old->games[i].path) & s.mask;
            while (s.table[at]) at = (at + 1) & s.mask;
            s.table[at] = i + 1;
            Taken(s, s.old->games[i].id);
        }
        char* end = Cat(Cat(full, g_gamesRoot), "\\");
        ScanFolder(s, full, end, end, true);
        if (g_xboxRoot[0] && _stricmp(g_xboxRoot, g_gamesRoot)) {
            end = Cat(Cat(full, g_xboxRoot), "\\");
            ScanFolder(s, full, end - 1, end, true);        // the \ belongs to the paths
        }
        if (_stricmp(g_homeRoot, g_gamesRoot) && _stricmp(g_homeRoot, g_xboxRoot)) ScanHomebrew(s, full);
        if (s.failed) s.broken = true;
        changed = s.count || (!s.broken && (!s.old || s.kept != s.old->count));     // also that there are none: the packages of before go
        if (changed) Checkpoint(s, true);
        LogNotify(0xE1000002, s.kept + s.count, GetTickCount() - start);        // games, ms
    }
    free(s.table);
    free(s.ids);
    free(s.seen);
    free(s.made);
    free(s.text);
    GamesPut(s.old);
    g_scanning = false;
    return changed;
}
// What a look at the folders can't show: a default.xex that was replaced or is gone. 500 at a time, from anywhere in the list after power-on, as a
// game can end this any time, then on from where the last look got to. And the pictures nobody asked for yet
static DWORD g_tended;
static void TendGames()
{
    GameIndex* x = GamesGrab();
    BYTE* icon = malloc(THUMB_MAX);
    bool changed = false, icons = false;
    char path[300];
    DWORD length;
    if (x && icon && PackIcons(x, icon) && SaveGames(x)) {      // only now: an index that points behind the file's end loses all pictures
        EnterCriticalSection(&g_iconFile);
        HANDLE f = OpenIcons(true);
        if (f != INVALID_HANDLE_VALUE) { CutIcons(f); CloseHandle(f); }
        LeaveCriticalSection(&g_iconFile);
    }
    if (x && icon) AskUnity(x, icon);
    BYTE* room = malloc(XEX_HEAD);
    if (room) LookAtPackages(room);
    free(room);
    if (!g_tended) g_tended = GetTickCount();
    DWORD from = g_tended;
    for (int k = 0; x && icon && k < x->count && !g_rescan && !g_ftp.wait; k++) {      // after an upload all of this comes again
        GameRec* g = &x->games[(from % x->count + k) % x->count];
        if (k < 500) g_tended++;
        else if (g->icon) continue;         // opening a path is a search through the whole folder
        GamePath(path, x, g);
        DWORD stamp = Stamp(path);
        if (stamp != g->stamp) {
            DWORD error = stamp ? 0 : GetLastError();
            if (stamp || error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) { g->created = 0; changed = true; }     // the next scan reads it again
        } else if (!g->icon && AddIcon(x, g, icon, &length)) icons = true;
        if (icons && !(k & 255)) { SaveGames(x); icons = false; }
        Sleep(k & 7 ? 1 : 20);              // the disk is the dash's
    }
    if (x && (changed || icons)) SaveGames(x);
    free(icon);
    GamesPut(x);
    if (changed) ScanGames();
}
#include "folderwatch.inl"
static bool FolderLine(const char* line, const char* key, char* root)      // key: "Games=HDD:\\"
{
    int n = (int)strlen(key);
    if (_strnicmp(line, key, n)) return false;
    char to[80], *start = Cat(to, ROOT), *p = start;
    for (line += n; (BYTE)*line >= ' ' && p < to + 80 - 1; ) *p++ = *line++;
    while (p > start && (p[-1] == '\\' || p[-1] == ' ')) p--;
    *p = 0;
    if (p > start) Cat(root, to);
    return p > start;
}
static void GamesSettings()                 // Games=, Xbox= and Homebrew=HDD:\folder in HDD:\NXEfix\nxefix.ini
{
    char text[1024], root[80], xbox[80], home[80];
    DWORD got = 0;
    Cat(root, GAMES_ROOT);
    Cat(home, ROOT "Homebrew");
    xbox[0] = 0;
    HANDLE f = CreateFileA(GAMES_FILES "nxefix.ini", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        ReadFile(f, text, sizeof(text) - 1, &got, NULL);
        CloseHandle(f);
    }
    text[got] = 0;
    for (char* line = text; line; ) {
        if (!FolderLine(line, "Games=HDD:\\", root) && !FolderLine(line, "Xbox=HDD:\\", xbox)) FolderLine(line, "Homebrew=HDD:\\", home);
        line = strchr(line, '\n');
        if (line) line++;
    }
    if (!xbox[0] && !Exists(Cat(xbox, ROOT "Xbox1") - sizeof(ROOT "Xbox1") + 1)) xbox[sizeof(ROOT "Xbox") - 1] = 0;      // or HDD:\Xbox
    if (strcmp(root, g_gamesRoot)) Cat(g_gamesRoot, root);     // a launch can be reading it
    if (strcmp(xbox, g_xboxRoot)) Cat(g_xboxRoot, xbox);
    if (strcmp(home, g_homeRoot)) Cat(g_homeRoot, home);
}
static DWORD WINAPI GamesThread(LPVOID)
{
    DWORD start = GetTickCount();
    bool late = false;
    Link();
    for (int i = 0; !Exists(ROOT "Content"); i++) {     // a slow disk: without it there would be no index and the wrong folder
        if (i == 30) g_loaded = late = true;    // nobody waits any more
        Sleep(100);
    }
    GamesSettings();
    g_iconEnd = 0;
    HbLoad();
    GameIndex* x = LoadGames();
    if (x) CheckIcons(x);
    if (!g_iconEnd) {                                   // no index, or another folder's: these are nobody's pictures
        HANDLE f = OpenIcons(true);
        if (f != INVALID_HANDLE_VALUE) { CutIcons(f); CloseHandle(f); }
    }
    if (x) PublishGames(x);
    if (x && late) GamesChanged();
    LogNotify(0xE1000004, x ? x->count : 0, GetTickCount() - start);            // games, ms
    g_loaded = true;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);              // nobody waits for the rest: pictures on screen go first
    for (int i = 0; i < 600 && !g_home; i++) Sleep(50);                         // the home page first
    ScanGames();
    TendGames();
    g_scans = 0;
    return 0;
}
static DWORD WINAPI RescanThread(LPVOID)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    ScanGames();
    TendGames();
    g_scans = 0;
    return 0;
}
static bool RunThread(LPTHREAD_START_ROUTINE run, int core)
{
    DWORD id;
    HANDLE t = CreateThread(NULL, 0x10000, run, NULL, CREATE_SUSPENDED, &id);
    if (!t) return false;
    XSetThreadProcessor(t, core);           // not where the dash draws
    SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL);
    ResumeThread(t);
    CloseHandle(t);
    return true;
}
void GamesStart()
{
    if (InterlockedCompareExchange(&g_gamesRun, 1, 0)) return;
    InitializeCriticalSection(&g_iconFile);
    g_icons = (IconSlot*)malloc(ICONS * sizeof(IconSlot));
    g_iconData = NULL;
    g_iconLate = false;
    g_iconMissed = GetTickCount() - 5000;
    g_iconWanted = g_icons ? CreateEvent(NULL, FALSE, FALSE, NULL) : NULL;
    g_scans = 1;
    if (!RunThread(GamesThread, 5)) { g_loaded = true; g_scans = 0; }
    if (g_iconWanted) RunThread(IconThread, 5);
}
void GamesHome() { g_home = true; }
bool GamesReady(DWORD wait)
{
    for (DWORD start = GetTickCount(); !g_loaded && g_gamesRun && GetTickCount() - start < wait; ) Sleep(5);
    return g_loaded;
}
void GamesReset()                           // the last dash's memory and threads are gone, whatever they held
{
    g_index = NULL;
    g_hb = NULL;
    g_indexLock = 0;
    g_loaded = g_home = g_rescan = g_scanning = false;
    memset(&g_look, 0, sizeof(g_look));
    g_looking = 0;
    g_iconWanted = NULL;
    if (g_packsLater) g_packsOld = true;
    g_packsLater = false;
    g_gamesRun = 0;
}
