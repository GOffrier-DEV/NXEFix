// Large libraries in the 9199 dash. Included by dashftp.cpp; GAME_CALLS go into kPatches.
// 1. The dash's list of all content (manager 928013C0) gets the games of gameindex.inl, as xam would have reported a package for each.
// 2. What Microsoft's code does with that list is right for some hundred items: it sorts by insertion, copies whole arrays every 16 items,
//    walks trees that have become chains, starts every load at once and keeps 48 KB for each game. The same results, faster and smaller.
//    That helps installed content too.
// 3. xam 17559 opens and reads the head of every package five times while it lists it. The dash gets by with once.
#include "games.h"
#include <string.h>

#ifndef DASH_NEW
extern "C" {
    LONG MmQueryStatistics(DWORD* statistics);
    void* __cdecl malloc(size_t);
    void __cdecl free(void*);
}
#define DASH_NEW(n)         ((BYTE* (*)(DWORD))0x92144098)(n)
#define DASH_DELETE(p)      ((void (*)(void*))0x921440A0)(p)
#define DASH_REALLOC(p, n)  ((BYTE* (*)(void*, DWORD))0x921506C0)(p, n)
#define ITEM_ORDER(a, b)    ((int (*)(const BYTE*, const BYTE*))0x921FFBC8)(a, b)           // of the list of content
#define ITEM_LESS(a, b)     ((char (*)(const BYTE*, const BYTE*))0x92275098)(a, b)          // of the library's tree
#define TITLE_LESS(m, a, b) ((char (*)(const DWORD*, DWORD, DWORD))0x9226F030)(m, a, b)     // of a list on screen
#define NO_PICTURE          ((const WCHAR*)0x92021398)
#define DASH_TITLE(m, id)   (*(DWORD (**)(DWORD, DWORD*))(*(DWORD*)(m) + 12))(m, id)
#define DASH_REMOVE(l, i)   ((int (*)(DWORD, const BYTE*))0x922769F0)(l, i)
#define DASH_DROP(node)     ((void (*)(BYTE*, int))0x922752B8)(node, 1)
#define DASH_NAME(to, from) ((void (*)(BYTE*, const BYTE*))0x9227A300)(to, from)
#endif
#define PENDING_ ((int)0x8000000A)
#define ITEM    512                         // XCONTENT_DATA_INTERNAL
#define META    37846                       // XCONTENT_METADATA
#define PACKAGE 0xE000                      // what a game's package would take
// an item's +472, unused in games: there is no package behind it, and it is not a game's first disc
#define NOTE(item)      (*(DWORD*)((item) + 472))
#define ONLY            0x4F4E4C00
#define LATER           1
#define HOMEMADE        2                   // homebrew
#define SORTED          4                   // HOMEMADE is known. Not so when xam has reported a package that was written while the dash runs

static bool OurItem(const BYTE* item) { return (*(const DWORD*)(item + 4) | 0x2000) == 0x7000 && !memcmp(item + 264, "PRISM_", 6); }        // 5000: original Xbox
static DWORD ItemId(const BYTE* item)
{
    DWORD v = 0;
    for (const char* s = (const char*)item + 270; *s; s++) v = v << 4 | (*s >= 'A' ? *s - 'A' + 10 : *s - '0');
    return v;
}
static void MakeItem(BYTE* item, DWORD device, const GameIndex* x, const GameRec* g)
{
    memset(item, 0, ITEM);
    *(DWORD*)item = device;
    *(DWORD*)(item + 4) = GameType(g);
    GameShown((WCHAR*)(item + 8), x, g);
    memcpy(item + 344, item + 8, 128);
    memcpy(item + 264, "PRISM_", 6);
    for (int k = 0; k < 8; k++) item[270 + k] = "0123456789ABCDEF"[g->id >> (28 - 4 * k) & 15];
    *(DWORD*)(item + 320) = g->title;
    *(ULONGLONG*)(item + 328) = PACKAGE;
    *(ULONGLONG*)(item + 336) = g->created;
    NOTE(item) = SORTED | (g->disc == HOMEBREW ? HOMEMADE : g->disc > 1 && g->disc < MAYBE ? LATER : 0);
}

// ---- 1. the list of content ----
static volatile int g_gamesShown;
static volatile DWORD g_gamesDevice;        // the hard disk. A package moved to a USB stick is a thing of its own
static __forceinline int GamesThatFit(int count)          // the library needs up to 12.5 KB for each while it is open
{
    DWORD s[26] = { sizeof(s) };
    if (MmQueryStatistics(s) < 0) return 0;
    DWORD most = s[3] > 0x4000 ? (s[3] - 0x4000) / 25 * 8 : 0;                      // 64 MB stay
    if (most > 20000) most = 20000;
    return count < (int)most ? count : (int)most;
}
static void MergeGames(DWORD* list, DWORD device)       // list: items, order, count, room
{
    GameIndex* x = GamesGrab();
    if (!x) return;
    BYTE *items = (BYTE*)list[0], one[ITEM];
    int stock = 0, count = GamesThatFit(x->count), i, n = 0;
    // the packages xam found: the index has the same games. Those that aren't in it any more go too
    BYTE* has = (BYTE*)DASH_NEW(x->count + 1);
    if (!has) { GamesPut(x); return; }
    memset(has, 0, x->count + 1);
    for (i = 0; i < (int)list[2]; i++) {
        BYTE* item = items + i * ITEM;
        if (OurItem(item) && *(DWORD*)item == device) {
            GameRec* g = GamesFind(x, ItemId(item));
            if (g) has[g - x->games] = 1;
        } else {
            if (stock != i) memcpy(items + stock * ITEM, item, ITEM);
            stock++;
        }
    }
    list[2] = stock;
    for (i = 0; i < count; i++) if (!x->games[i].hidden) n++;
    items = (BYTE*)DASH_REALLOC(items, (stock + n + 64) * ITEM);
    if (items) {
        list[0] = (DWORD)items;
        list[3] = stock + n + 64;
        list[2] = stock + n;
        // both are in order: from the back, so that everything has to move only once
        int to = stock + n - 1, from = stock - 1;
        for (i = count - 1; i >= 0; ) {
            if (x->games[i].hidden) { i--; continue; }
            MakeItem(one, device, x, &x->games[i]);     // not in the list yet: before the first of ours the others lie right behind the gap
            if (!has[i]) NOTE(one) |= ONLY;
            for (; from >= 0 && ITEM_ORDER(items + from * ITEM, one) > 0; from--) memcpy(items + to-- * ITEM, items + from * ITEM, ITEM);
            memcpy(items + to-- * ITEM, one, ITEM);
            i--;
        }
        g_gamesShown = n;
    }
    LogNotify(0xE1000005, n, x->count);     // games in the list, games there are
    DASH_DELETE(has);
    GamesPut(x);
}
static int DeviceHook(DWORD* manager, DWORD* device, DWORD c, DWORD d, DWORD e, DWORD f)    // 92201DA0: reads the content of one device
{
    int r = ((int (*)(DWORD*, DWORD*, DWORD, DWORD, DWORD, DWORD))0x92201DA0)(manager, device, c, d, e, f);
    if ((device[65] & 0x1F) != 1) return r;
    g_gamesDevice = device[64];
    if (GamesReady(3000)) MergeGames(manager + 6, device[64]);
    return r;
}
static volatile bool g_changed;
void GamesChanged() { g_changed = true; }
// The manager reads all content again; open scenes get to know as for any change. Only on the dash's thread: from another one it waited for the
// library that was just opening, and that one for it
static void TellChanged()
{
    BYTE* manager = g_changed ? *(BYTE* volatile*)0x928013C0 : NULL;
    if (!manager) return;
    g_changed = false;
    ((void (*)(BYTE*, int))0x922008E0)(manager + 4, 1);
}
void GamesIconLate()                        // the library's lists look again when its last change is newer than they are
{
    BYTE* library = DashRunning() ? *(BYTE* volatile*)0x92814988 : NULL;
    if (library) *(volatile DWORD*)(library + 496) = GetTickCount();
}

// ---- 2. arrays, sorting, the tree ----
static int RoomHook(DWORD* list, int more)  // 921FFEF8, CArray::_AllocCheck: room for 16 more was all it made
{
    DWORD count = list[2];
    if (count + more <= list[3]) return 1;
    DWORD room = count + (count < 64 ? 16 : count / 2);
    BYTE* p = DASH_REALLOC((void*)list[0], room * ITEM);
    if (!p && room > count + 16) p = DASH_REALLOC((void*)list[0], (room = count + 16) * ITEM);
    if (!p) return 0;
    list[0] = (DWORD)p;
    list[3] = room;
    return 1;
}
// 9226F898 fills the list on screen again after every change and sorted each title in by comparing it with all before it
static int AppendHook(DWORD* list, const DWORD* title, DWORD value)     // 9226F4C8, called from there only
{
    DWORD* v = (DWORD*)list[4];             // pairs: title, value
    if ((int)list[2] >= (int)list[3]) {
        DWORD room = list[2] + list[2] / 2 + 64;
        DWORD* p = (DWORD*)DASH_NEW(room * 8);
        if (!p) return 0;
        memcpy(p, v, list[2] * 8);
        DASH_DELETE(v);
        list[3] = room;
        list[4] = (DWORD)p;
        v = p;
    }
    v[2 * list[2]] = *title;
    v[2 * list[2]++ + 1] = value;
    return 1;
}
struct Pair { DWORD title, value; };
static __forceinline void SortTitles(DWORD* list)
{
    int n = list[2], i;
    Pair *v = (Pair*)list[4], t;
    const DWORD* mode = list + 5;
    if (n < 2) return;
    Pair *w = (Pair*)DASH_NEW(n * 8), *to = w;
    if (!w) {                               // slower, in place
        for (int gap = n / 2; gap; gap /= 2)
            for (i = gap; i < n; i++) {
                int j = i;
                for (t = v[i]; j >= gap && TITLE_LESS(mode, t.title, v[j - gap].title); j -= gap) v[j] = v[j - gap];
                v[j] = t;
            }
        return;
    }
    Pair* from = v;
    for (int size = 1; size < n; size *= 2) {
        for (i = 0; i < n; i += 2 * size) {
            int a = i, m = i + size < n ? i + size : n, b = m, end = i + 2 * size < n ? i + 2 * size : n, k = i;
            if (m < end && TITLE_LESS(mode, from[m].title, from[m - 1].title))
                while (a < m && b < end) to[k++] = TITLE_LESS(mode, from[b].title, from[a].title) ? from[b++] : from[a++];
            while (a < m) to[k++] = from[a++];
            while (b < end) to[k++] = from[b++];
        }
        Pair* p = from; from = to; to = p;
    }
    if (from != v) memcpy(v, from, n * 8);
    DASH_DELETE(w);
}
static int FillHook(DWORD* scene)           // 9226F898
{
    int r = ((int (*)(DWORD*))0x9226F898)(scene);
    SortTitles(scene + 824);
    return r;
}
// The library also has all items in one sorted array, and 92201BE8 put each new one into its place there: everything behind it moved on by 512
// bytes, 50 GB in all for 20,000 games, minutes with the dash standing still. While 92277538 takes over a new list (its lock is held from
// 922770B0 to 92274C08) they are only added at the end, and sorted once
static struct { volatile DWORD thread; DWORD* list; int sorted; } g_bulk;      // list: items, compare, count, room
typedef int (*ItemOrder)(const BYTE* a, const BYTE* b);
static void SortItems(DWORD* list, int sorted)
{
    int n = list[2], i;
    BYTE* items = (BYTE*)list[0];
    ItemOrder order = (ItemOrder)list[1];
    BYTE one[ITEM];
    int *v = (int*)DASH_NEW(n * 8), *from = v, *to = v + n;
    if (!v) {                               // no memory: one by one, as the dash does it
        list[2] = sorted;
        for (i = sorted; i < n; i++) {
            memcpy(one, items + i * ITEM, ITEM);
            ((int (*)(DWORD*, const BYTE*))0x92201BE8)(list, one);
        }
        return;
    }
    for (i = 0; i < n; i++) v[i] = i;
    for (int size = 1; size < n; size *= 2) {
        for (i = 0; i < n; i += 2 * size) {
            int a = i, m = i + size < n ? i + size : n, b = m, end = i + 2 * size < n ? i + 2 * size : n, k = i;
            if (m < end && order(items + from[m] * ITEM, items + from[m - 1] * ITEM) < 0)
                while (a < m && b < end) to[k++] = order(items + from[b] * ITEM, items + from[a] * ITEM) < 0 ? from[b++] : from[a++];
            while (a < m) to[k++] = from[a++];
            while (b < end) to[k++] = from[b++];
        }
        int* p = from; from = to; to = p;
    }
    for (i = 0; i < n; i++) {               // from[i]: which one belongs at i. Each is moved once, around its circle
        if (from[i] < 0 || from[i] == i) continue;
        memcpy(one, items + i * ITEM, ITEM);
        int at = i;
        for (;;) {
            int next = from[at];
            from[at] = -1;
            if (next == i) break;
            memcpy(items + at * ITEM, items + next * ITEM, ITEM);
            at = next;
        }
        memcpy(items + at * ITEM, one, ITEM);
    }
    DASH_DELETE(v);
}
static int BulkStart(DWORD library, DWORD changed)          // 922770B0 in 92277538
{
    int r = ((int (*)(DWORD, DWORD))0x922770B0)(library, changed);
    g_bulk.list = NULL;
    g_bulk.thread = GetCurrentThreadId();
    return r;
}
static int InsertHook(DWORD* list, const BYTE* item)        // 92201BE8 in 92276528
{
    if (g_bulk.thread != GetCurrentThreadId() || !list[1] || (g_bulk.list && g_bulk.list != list))
        return ((int (*)(DWORD*, const BYTE*))0x92201BE8)(list, item);
    if (!RoomHook(list, 1)) return -1;
    if (!g_bulk.list) { g_bulk.list = list; g_bulk.sorted = list[2]; }
    memcpy((BYTE*)list[0] + list[2] * ITEM, item, ITEM);
    return list[2]++;
}
static int BulkEnd(DWORD* news)                             // 92274C08 in 92277538
{
    DWORD* list = g_bulk.list;
    g_bulk.thread = 0;
    g_bulk.list = NULL;
    if (list) SortItems(list, g_bulk.sorted);
    return ((int (*)(DWORD*))0x92274C08)(news);
}
// 922762A8: the library's items by device, title id, .. . They arrive in just that order, which made its tree a chain. Now a node is above
// those with a smaller hash (a treap): a search is short in any order, and everything else can walk the tree as before
static DWORD Weight(const BYTE* item)
{
    DWORD h = 0x811C9DC6 ^ *(const DWORD*)item ^ *(const DWORD*)(item + 320);
    for (int i = 0; i < 42 && item[264 + i]; i++) h = (h ^ item[264 + i]) * 0x01000193;
    return (h ^ h >> 15) * 0x9E3779B1;
}
#define LEFT(node)  (*(BYTE**)((node) + 516))
#define RIGHT(node) (*(BYTE**)((node) + 520))
static BYTE* TreeHook(BYTE** root, const BYTE* item, char* isNew)       // returns the item's flag, a byte
{
    DWORD weight = Weight(item);
    BYTE **at = root, *n;
    BYTE** place = NULL;                    // where it goes if it isn't there
    while ((n = *at) != NULL) {
        if (!place && Weight(n) < weight) place = at;
        if (ITEM_LESS(item, n)) at = &LEFT(n);
        else if (ITEM_LESS(n, item)) at = &RIGHT(n);
        else break;
    }
    *isNew = !n;
    if (n) return n + ITEM;
    n = (BYTE*)DASH_NEW(528);
    if (!n) {                               // no memory: as one that is there already
        static BYTE there;
        there = 1;
        *isNew = 0;
        return &there;
    }
    memcpy(n, item, ITEM);
    n[ITEM] = 1;
    if (!place) place = at;
    BYTE *t = *place, **l = &LEFT(n), **r = &RIGHT(n);
    while (t) {
        if (ITEM_LESS(t, n)) { *l = t; l = &RIGHT(t); t = *l; }
        else { *r = t; r = &LEFT(t); t = *r; }
    }
    *l = *r = NULL;
    *place = n;
    return n + ITEM;
}

// ---- 2. memory: 712 bytes for our games instead of 38,408 ----
// The library keeps for each item (92278AB0) the item, the whole head of its package and, behind that, 48 bytes of its own at 38360. Of our
// games' heads only the first bytes are used: the pictures come from GameIcon, the texts from the item. So the objects lie into each other:
// one every 712 bytes, its own 48 bytes in the gap the one 53 places further on leaves.
#define STRIDE 712
#define HEAD   112                          // of the package's head
#define TAIL   38360
#define ASKED  (TAIL % STRIDE + 48)         // a byte: its achievements were asked for
#define BLOCK_ 1024
#define BLOCKS 32
typedef char Fits[TAIL % STRIDE >= ITEM + HEAD && ASKED < STRIDE ? 1 : -1];
static struct { BYTE* block[BLOCKS]; BYTE* unused; int blocks, live; volatile LONG started, loaded; } g_content;
static CRITICAL_SECTION g_contentLock;
static bool Ours(const BYTE* object)
{
    for (int i = 0; i < g_content.blocks; i++) if ((DWORD)(object - g_content.block[i]) < BLOCK_ * STRIDE) return true;
    return false;
}
static bool g_loadsOurs;                    // LoadHook is making the objects of one of our games
static int ContentAlloc(BYTE** to)          // 92278AB0 in 9227BD50
{
    BYTE* p = NULL;
    if (g_loadsOurs) {
        EnterCriticalSection(&g_contentLock);
        if (!g_content.unused && g_content.blocks < BLOCKS) {
            BYTE* b = (BYTE*)DASH_NEW(BLOCK_ * STRIDE + TAIL + 48);
            if (b) {
                g_content.block[g_content.blocks++] = b;
                for (int i = BLOCK_ - 1; i >= 0; i--) { *(BYTE**)(b + i * STRIDE) = g_content.unused; g_content.unused = b + i * STRIDE; }
            }
        }
        p = g_content.unused;
        if (p) { g_content.unused = *(BYTE**)p; g_content.live++; }
        LeaveCriticalSection(&g_contentLock);
        if (p) {                            // the constructor's
            memset(p, 0, ITEM);
            memset(p + TAIL, 0, 48);
            *(DWORD*)(p + TAIL + 44) = 1;
            p[ASKED] = 0;
        }
        *to = p;
        return p ? 0 : 0x8007000E;
    }
    return ((int (*)(BYTE**))0x92278AB0)(to);
}
static void ContentFree(BYTE* object)       // instead of the dash's delete in 92278C88
{
    EnterCriticalSection(&g_contentLock);
    bool ours = Ours(object);
    if (ours) {
        *(BYTE**)object = g_content.unused;
        g_content.unused = object;
        if (!--g_content.live) {            // the library is closed
            for (int i = 0; i < g_content.blocks; i++) DASH_DELETE(g_content.block[i]);
            memset(&g_content, 0, sizeof(g_content));
        }
    }
    LeaveCriticalSection(&g_contentLock);
    if (!ours) DASH_DELETE(object);
}
static const BYTE* TitleContent(DWORD title)                // the object of one of our games, or NULL
{
    BYTE** node = title ? *(BYTE***)(title + 40) : NULL;
    return node && g_content.live && Ours(node[0]) ? node[0] : NULL;
}

// ---- 2. loading ----
// 9227BD50 makes a game's objects and gives its package to a loader thread, all games in one go: 5 KB more for each that waits
static int LoadHook(DWORD* task, char* changed, DWORD c)
{
    bool ours = OurItem((const BYTE*)(task + 6));
    if (ours && g_content.started - g_content.loaded >= 2048) return PENDING_;     // the next round, 0.1 s later
    // The library has one row for a title. The first one made gives it its name and picture and is the one that starts (92278DC8): disc 1,
    // not whichever folder's hash is the smallest. The others wait for the next round
    if (ours && (NOTE((BYTE*)(task + 6)) & LATER)) { NOTE((BYTE*)(task + 6)) &= ~LATER; return PENDING_; }
    g_loadsOurs = ours;
    int r = ((int (*)(DWORD*, char*, DWORD))0x9227BD50)(task, changed, c);
    g_loadsOurs = false;
    if (ours && (task[4] == 10 || task[4] == 20)) InterlockedIncrement(&g_content.started);
    return r;
}
static void PutHead(BYTE* to, const BYTE* item)             // the first 40 bytes of a package's head
{
    *(DWORD*)to = *(const DWORD*)(item + 4);
    *(DWORD*)(to + 4) = 2;
    *(ULONGLONG*)(to + 8) = PACKAGE;
    *(DWORD*)(to + 28) = *(const DWORD*)(item + 320);
}
// XamContentGetMetaDataInternal on a loader thread; to: behind the item. The dash has one loader for each type of content: 9227AE60 for 7000,
// 9227B050 for 5000. Any that isn't hooked writes all of a head, 38 KB, over the objects behind this one and the counts of those in front of it
static int LoadedHook(const BYTE* item, BYTE* to, void* overlapped)
{
    if (!OurItem(item)) return ((int (*)(const BYTE*, BYTE*, void*))0x92741794)(item, to, overlapped);
    memset(to, 0, HEAD);
    PutHead(to, item);
    InterlockedIncrement(&g_content.loaded);
    return 0;
}
static int DescriptionHook(const BYTE* head, WCHAR* name, int nameRoom, WCHAR* text, int room)      // XamContentGetLocalizedString there
{
    if (!OurItem(head - ITEM)) return ((int (*)(const BYTE*, WCHAR*, int, WCHAR*, int))0x92741774)(head, name, nameRoom, text, room);
    if (text) *text = 0;                    // game folders have none
    return 0;
}
static int AttributesHook(const BYTE* item, DWORD* to, void* overlapped)            // XamContentGetAttributesInternal
{
    if (!OurItem(item)) return ((int (*)(const BYTE*, DWORD*, void*))0x92741764)(item, to, overlapped);
    ULONGLONG when = *(const ULONGLONG*)(item + 336);
    to[0] = FILE_ATTRIBUTE_NORMAL;
    for (int i = 1; i < 7; i += 2) { to[i] = (DWORD)(when >> 32); to[i + 1] = (DWORD)when; }
    to[7] = 0;
    to[8] = PACKAGE;
    return 0;
}
static int MetaHook(const BYTE* item, BYTE* to, void* overlapped)       // XamContentGetMetaDataInternal elsewhere: all of it
{
    if (!OurItem(item) || overlapped) return ((int (*)(const BYTE*, BYTE*, void*))0x92741794)(item, to, overlapped);
    memset(to, 0, META);
    PutHead(to, item);
    memcpy(to + 205, item + 8, 128);
    memcpy(to + 4941, item + 8, 126);
    const WCHAR* url = GameIcon(ItemId(item));                          // memory://address,size
    if (url) {
        DWORD v[2] = { 0, 0 };
        int k = 0;
        for (url += 9; *url; url++) if (*url == ',') k = 1; else v[k] = v[k] << 4 | (*url >= 'A' ? *url - 'A' + 10 : *url - '0');
        if (v[1] <= 0x4000) {
            for (k = 0; k < 2; k++) {
                memcpy(to + 5070 + 4 * k, &v[1], 4);
                memcpy(to + 5078 + 0x4000 * k, (const void*)v[0], v[1]);
            }
        }
    }
    return 0;
}
static __forceinline const WCHAR* Picture(DWORD title, DWORD stock)
{
    const BYTE* object = TitleContent(title);
    if (!object) return (const WCHAR*)(title + stock);
    const WCHAR* url = GameIcon(ItemId(object));
    return url ? url : NO_PICTURE;
}
static const WCHAR* PictureHook(DWORD title) { return Picture(title, 8658); }       // 92282DE8, asked for the rows on screen
static const WCHAR* XboxPictureHook(DWORD title) { return Picture(title, 9474); }   // 92282288, the same of an original Xbox title
static int MountHook(char* name, const BYTE* item, DWORD* license)      // 92280D48 in 9227EEB0: has the licence changed with the profile?
{
    return OurItem(item) ? 1 : ((int (*)(char*, const BYTE*, DWORD*))0x92280D48)(name, item, license);
}
// Every title gets a task that reads its achievements, 88 bytes, looked at ten times a second; before one is made all of them are searched.
// With many games those tasks are made when a title comes into view, which is also when the dash moves them to the front
#define MANY 200
static BYTE* AchievementsHook(DWORD library, DWORD title, const ULONGLONG* xuid)    // 92274CF0 for a new title, for all after a sign-in
{
    BYTE* object = g_gamesShown > MANY ? (BYTE*)TitleContent(title) : NULL;
    if (object) { object[ASKED] = 0; return NULL; }
    return ((BYTE* (*)(DWORD, DWORD, const ULONGLONG*))0x92274CF0)(library, title, xuid);
}
static int VisibleHook(DWORD library, DWORD title, int front)           // 92275340
{
    BYTE* object = g_gamesShown > MANY ? (BYTE*)TitleContent(title) : NULL;
    if (object && !object[ASKED]) {
        ULONGLONG none = 0;
        object[ASKED] = 1;
        ((BYTE* (*)(DWORD, DWORD, const ULONGLONG*))0x92274CF0)(library, title, &none);
    }
    return ((int (*)(DWORD, const DWORD*, int))0x92274B98)(library + 488, &title, front);
}

// ---- homebrew ----
// A label and a collection of its own. The dash's collections are numbers: 8 all games, 4 games, 5 originals, .. Number 1 has a name, "47", and a
// place in every table, but the menu never offers it and no title is in it. The menu (92270940) has room for ten and fills eight at most.
#define StockText ((const WCHAR* (*)(DWORD, int))0x9226ABB0)
static bool HomebrewTitle(const DWORD* title)
{
    BYTE* object = (BYTE*)TitleContent((DWORD)title);
    if (object && !(NOTE(object) & SORTED)) {
        GameIndex* x = GamesGrab();
        const GameRec* g = GamesFind(x, ItemId(object));
        NOTE(object) |= g && g->disc == HOMEBREW ? SORTED | HOMEMADE : SORTED;
        GamesPut(x);
    }
    return object ? (NOTE(object) & HOMEMADE) != 0 : HomebrewPackage(title[2]);
}
static const WCHAR* LabelHook(const DWORD* title, int text)         // in 92279278: of type 4000, 7000 and 40000; arcade; demo
{
    return HomebrewTitle(title) ? L"Homebrew" : StockText(*(const DWORD*)0x927F1660, text);
}
static const WCHAR* CollectionHook(DWORD strings, int text) { return text == 47 ? L"Homebrew" : StockText(strings, text); }
extern "C" int InCollection(const DWORD* list, const DWORD* title)  // those the dash has no answer for, and 3, 4, 6: kWords sends them here
{
    const DWORD type = title[4];
    const bool home = HomebrewTitle(title);
    switch (list[820]) {
    case 1: return home;
    case 3: return !home && type == 0xD0000;
    case 4: return !home && (type == 0x7000 || type == 0x4000 || type == 0x40000);
    case 6: return !home && (type == 0x80000 || ((char (*)(const DWORD*))0x9226CF18)(title));
    }
    return 0;
}
static __declspec(naked) void InCollectionHook()                    // 9226ED70, behind the switch in 9226EC40: that has saved lr
{
    __asm {
        bl InCollection
        lis r12, 0x9226
        ori r12, r12, 0xED74
        mtctr r12
        bctr
    }
}
// Before the last entry. Asked again and again while the library loads: the index knows without a look at each title
extern "C" int Collections(DWORD arcade, DWORD* menu)
{
    const DWORD* library = (const DWORD*)menu[799];
    // demos that are all homebrew: no collection of demos. 30, 32: the demos; 54: number of trials
    if (library[32] && !library[54]) {
        const DWORD* const* demo = (const DWORD* const*)library[30];
        DWORD i = 0, k;
        while (i < library[32] && HomebrewTitle(demo[i])) i++;
        for (k = 0; i == library[32] && k < menu[813]; k++) if (menu[803 + k] == 6) {
            for (menu[813]--; k < menu[813]; k++) menu[803 + k] = menu[804 + k];
        }
    }
    if ((library[36] || library[32] || *(const int*)(library + 22) > 0) && HomebrewThere()) menu[803 + menu[813]++] = 1;
    return ((int (*)(DWORD))0x9226EF40)(arcade);
}
static __declspec(naked) void CollectionsHook()     // 92270B40: r31 is the menu
{
    __asm {
        stwu r1, -0x60(r1)
        mflr r12
        stw r12, 0x50(r1)
        mr r4, r31
        bl Collections
        lwz r12, 0x50(r1)
        mtlr r12
        addi r1, r1, 0x60
        blr
    }
}

// ---- other places ----
static int DeleteHook(const BYTE* item, void* overlapped)   // XamContentDeleteInternal. The game's folder is never touched
{
    if (!OurItem(item)) return ((int (*)(const BYTE*, void*))0x927415A4)(item, overlapped);
    if (*(const DWORD*)item == g_gamesDevice) GamesHide(ItemId(item));      // comes back with the next start of the dash, as before
    if (!(NOTE(item) & ONLY)) return ((int (*)(const BYTE*, void*))0x927415A4)(item, overlapped);
    ((void (*)(int, const BYTE*))0x922009D8)(1, item);      // xam's word for "deleted"
    return 0;
}
// The library's question before that (9226D6A8 in 9226E400). For everything not installed from a disc it says that the profile the game was
// downloaded with can download it again, which nobody can. The one for games from a disc only asks
static int DeleteTextHook(DWORD box, const WCHAR* text, const WCHAR* name)      // name: the title's, at +8244
{
    if (TitleContent((DWORD)name - 8244)) text = ((const WCHAR* (*)(DWORD, int))0x9226ABB0)(*(const DWORD*)0x927F1660, 20);
    return ((int (*)(DWORD, const WCHAR*, const WCHAR*))0x9226D6A8)(box, text, name);
}
// A game has gone from the list. 92279720 takes everything of the title on that device out of its row: with a second folder (another disc, a
// real copy) the row vanished until the library was opened again. Only what has gone goes, and the row takes the name of what is first now
static int RemoveHook(DWORD library, const BYTE* item)      // 922769F0 in 92277538
{
    DWORD titles = library + 68, id = *(const DWORD*)(item + 320);
    const DWORD type = *(const DWORD*)(item + 4);
    BYTE* title = type == 0x7000 || type == 0x5000 ? (BYTE*)DASH_TITLE(titles, &id) : NULL;
    if (!title) return DASH_REMOVE(library, item);
    int others = 0;
    bool ours = OurItem(item);
    BYTE **at = NULL, *node;
    for (BYTE** p = (BYTE**)(title + 40); (node = *p) != NULL; p = (BYTE**)(node + 4)) {
        const BYTE* o = *(BYTE**)node;
        if (*(const DWORD*)o == *(const DWORD*)item && *(const DWORD*)(o + 4) == type && !strncmp((const char*)o + 264, (const char*)item + 264, 42)) at = p;
        else { others++; ours |= OurItem(o); }
    }
    if (!ours || !others) return DASH_REMOVE(library, item);
    char isNew;
    *TreeHook((BYTE**)(library + 524), item, &isNew) = 0;
    if (at) {
        node = *at;
        *at = *(BYTE**)(node + 4);
        if (*(BYTE***)(title + 44) == (BYTE**)(node + 4)) *(BYTE***)(title + 44) = at;
        --*(int*)(title + 48);
        DASH_DROP(node);
        *(DWORD*)(title + 8240) = GetTickCount();
        DASH_NAME(title + 8244, **(BYTE***)(title + 40) + 8);
    }
    return 0;
}
static int StorageHook(DWORD* list, const BYTE* item)       // 922016D0 in Memory: what takes no space isn't listed
{
    if (OurItem(item) && (NOTE(item) & ONLY)) return -1;
    return ((int (*)(DWORD*, const BYTE*))0x922016D0)(list, item);
}

// ---- 3. xam: one look at a package ----
// 816875B8 finds the next package. For its name, title name, size, .. 816836D0 opened the file by its whole path five times. The first time now
// reads all of that part; only in the dash and only from finding a package until it is handed over, so nothing old is ever used.
#define SEEN 5078                           // up to the picture
static struct { volatile DWORD thread; BYTE* head; } g_seen;
#define XamHead(a, b, c, d, e, f, g, h) \
    ((int (*)(DWORD, const DWORD*, DWORD, void*, DWORD, DWORD, DWORD, DWORD))0x816836D0)(a, b, c, d, e, f, g, h)
// Not on a thread of another title: the dash can end in between, a thread of the next one can have the same number, and head is gone
static bool Seeing() { return g_seen.thread == GetCurrentThreadId() && (KeGetCurrentProcessType() != 1 || DashRunning()); }
static void Unsee() { free(g_seen.head); g_seen.head = NULL; }
static int SeenHook(DWORD app, const DWORD* item, DWORD size, void* to, DWORD length, DWORD from, DWORD verify, DWORD h)
{
    if (g_seen.head && Seeing() && !verify && !h && from + length <= SEEN) { memcpy(to, g_seen.head + from, length); return 0; }
    return XamHead(app, item, size, to, length, from, verify, h);
}
static int FirstLookHook(DWORD app, const DWORD* item, DWORD size, void* to, DWORD length, DWORD from, DWORD verify, DWORD h)     // 81684984
{
    if (Seeing()) {
        Unsee();
        BYTE* p = (BYTE*)malloc(SEEN);
        if (p && XamHead(app, item, size, p, SEEN, 0, 0, 0) >= 0) g_seen.head = p;
        else free(p);
    }
    return SeenHook(app, item, size, to, length, from, verify, h);
}
static void Seen() { Unsee(); __sync(); g_seen.thread = 0; }
static DWORD FindHook(HANDLE h, DWORD flags, void* to, DWORD size, DWORD* got, void* overlapped)
{
    bool mine = DashRunning() && !InterlockedCompareExchange((LONG*)&g_seen.thread, GetCurrentThreadId(), 0);
    DWORD r = ((DWORD (*)(HANDLE, DWORD, void*, DWORD, DWORD*, void*))0x816F1070)(h, flags, to, size, got, overlapped);
    if (r && mine) Seen();
    return r;
}
static int DetailsHook(DWORD a, DWORD b)    // 81685588, the last that reads the package
{
    int r = ((int (*)(DWORD, DWORD))0x81685588)(a, b);
    if (Seeing()) Seen();
    return r;
}
#define XAM_STUBS 0x81A7F600                // behind guide.cpp's
static void PatchXamScan()                  // once per power-on
{
    static const XamHook kXam[] = {
        { 0x81684984, 0x4BFFED4D, (void*)FirstLookHook },
        { 0x816849E4, 0x4BFFECED, (void*)SeenHook }, { 0x81684A28, 0x4BFFECA9, (void*)SeenHook }, { 0x81684CC0, 0x4BFFEA11, (void*)SeenHook },
        { 0x81684D08, 0x4BFFE9C9, (void*)SeenHook }, { 0x81684DC0, 0x4BFFE911, (void*)SeenHook }, { 0x81684840, 0x4BFFEE91, (void*)SeenHook },
        { 0x816878E4, 0x4BFFDCA5, (void*)DetailsHook }, { 0x816878B0, 0x480697C1, (void*)FindHook },
    };
    static bool done;
    if (done) return;
    done = true;
    XamHooks(kXam, sizeof(kXam) / sizeof(kXam[0]), XAM_STUBS);
}
// The tray (xam 816AE338). The first look at it after power-on takes "open" for "the disc has just gone" and starts "the dash", which is
// 17559's: with an open tray ours was ended a second after it began. Nothing to start when it runs; from a game it is ours that comes
static LONG TrayHook(const char* path, const char*, const char*, DWORD flags)      // always "", NULL, NULL, 2000
{
    char full[340];
    const bool runs = DashRunning();
    LogNotify(0xE6000006, runs, flags);
    if (runs) return 0;
    if (GuideDashFull(full)) { path = full; flags |= 0x20000; }     // no launch data: without a path xam takes away what the game has left (8169D448)
    return ((LONG (*)(const char*, const char*, const char*, DWORD))0x816A0D70)(path, NULL, NULL, flags);
}
static void PatchTray()                     // once per power-on, before that first look
{
    static const XamHook kTray = { 0x816AE448, 0x4BFF2929, (void*)TrayHook };
    XamHooks(&kTray, 1, 0x81A7F700);
}
static void GameLibReset()                  // Watch, before the dash is patched
{
    PatchTray();
    memset(&g_content, 0, sizeof(g_content));
    InitializeCriticalSection(&g_contentLock);
    g_gamesShown = 0;
    g_changed = false;
    g_loadsOurs = false;
    memset(&g_bulk, 0, sizeof(g_bulk));
    g_seen.head = NULL;                     // should the last dash have ended in between: a few KB of xam's heap at most
    g_seen.thread = 0;
    PatchXamScan();
}

#define GAME_CALLS \
    { 0x9220238C, 0x4BFFFA15, (void*)DeviceHook }, \
    { 0x921FFEF8, 0x7D8802A6, (void*)RoomHook }, \
    { 0x9226FC60, 0x4BFFFC39, (void*)FillHook }, { 0x9226F4C8, 0x7D8802A6, (void*)AppendHook }, \
    { 0x922762A8, 0x7D8802A6, (void*)TreeHook }, \
    { 0x9227757C, 0x4BFFFB35, (void*)BulkStart }, { 0x922765A4, 0x4BF8B645, (void*)InsertHook }, { 0x922776D4, 0x4BFFD535, (void*)BulkEnd }, \
    { 0x922776B8, 0x4BFFF339, (void*)RemoveHook }, \
    { 0x9227C2FC, 0x4BFFC7B5, (void*)ContentAlloc }, { 0x92278C90, 0x4BECB410, (void*)ContentFree }, \
    { 0x9227C694, 0x4BFFF6BC, (void*)LoadHook }, \
    { 0x9227AEA0, 0x484C68F5, (void*)LoadedHook }, { 0x9227AF08, 0x484C686D, (void*)DescriptionHook }, \
    { 0x9227B080, 0x484C6715, (void*)LoadedHook }, { 0x9227B0E8, 0x484C668D, (void*)DescriptionHook }, \
    { 0x9227A7B4, 0x484C6FB1, (void*)AttributesHook }, { 0x922C87F8, 0x48478F6D, (void*)AttributesHook }, \
    { 0x922C8958, 0x48478E0D, (void*)AttributesHook }, \
    { 0x922A35CC, 0x4849E1C9, (void*)MetaHook }, { 0x922C89A0, 0x48478DF5, (void*)MetaHook }, \
    { 0x92282DE8, 0x386321D2, (void*)PictureHook }, { 0x92282288, 0x38632502, (void*)XboxPictureHook }, \
    { 0x9227EF1C, 0x48001E2D, (void*)MountHook }, \
    { 0x92276660, 0x4BFFE691, (void*)AchievementsHook }, { 0x92277CA8, 0x4BFFD049, (void*)AchievementsHook }, \
    { 0x92275340, 0x7D8802A6, (void*)VisibleHook }, \
    { 0x922800E4, 0x484C14C1, (void*)DeleteHook }, { 0x922ABD6C, 0x48495839, (void*)DeleteHook }, \
    { 0x922AC1EC, 0x484953B9, (void*)DeleteHook }, \
    { 0x9226E650, 0x4BFFF059, (void*)DeleteTextHook }, \
    { 0x922A7BD0, 0x4BF59B01, (void*)StorageHook }, \
    { 0x922792B4, 0x806B1660, (void*)LabelHook }, { 0x92279380, 0x806B1660, (void*)LabelHook }, { 0x92279390, 0x806B1660, (void*)LabelHook }, \
    { 0x92270CC4, 0x4BFF9EED, (void*)CollectionHook }, { 0x9227053C, 0x4BFFA675, (void*)CollectionHook }, \
    { 0x9226ED70, 0x38600000, (void*)InCollectionHook }, { 0x92270B40, 0x4BFFE401, (void*)CollectionsHook },
