// Homebrew: names and pictures from xboxunity.net. Included by gameindex.inl.
// A game has a media id and a resource named after its title id. Homebrew has no media id, and that resource only when it has achievements: then
// it keeps its title id, which they belong to, and its own picture. Without it the id is often missing or somebody else's (FFFE07D1), and one row
// of the library is one title: each of those gets a number of its own.
// HDD:\NXEfix\homebrew.dat keeps what the site said, also that it knows nothing. It may be deleted: then everything is asked again.
#include "unity.h"
#include "noicon.inl"
#include <stddef.h>
extern "C" {
    LONG XexLoadImage(const char* name, DWORD flags, DWORD version, HANDLE* module);
    LONG XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
    LONG XexUnloadImage(HANDLE module);
}
#define UNITY_MODULE "\\Device\\Harddisk0\\Partition1\\NXEfix\\unity.xex"
#define HB_MOST  200
#define HB_PACKS 64
#define HB_MAGIC 0x50484232                 // PHB2
struct HbName { DWORD id, stamp; WCHAR name[64]; };     // name empty: the site doesn't know it
struct HbFile { DWORD magic, count, sum, packs, pack[HB_PACKS]; HbName all[HB_MOST]; };       // pack: title ids of installed packages
#define HB_HEAD  offsetof(HbFile, all)
static DWORD HbSum(const HbFile* h) { return Sum(Sum(HB_MAGIC, &h->packs, HB_HEAD - 12), h->all, h->count * sizeof(HbName)); }
static HbFile* volatile g_hb;               // the dash's memory; only grows

static HbName* HbFind(const GameRec* g)
{
    HbFile* h = g_hb;
    for (DWORD i = 0; h && i < h->count; i++) if (h->all[i].id == g->id && h->all[i].stamp == g->stamp) return &h->all[i];
    return NULL;
}
static __forceinline void HbLoad()
{
    HbFile* h = (HbFile*)malloc(sizeof(HbFile));
    if (!h) return;
    HANDLE f = CreateFileA(GAMES_FILES "homebrew.dat", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        if (!GetBytes(f, h, HB_HEAD) || h->magic != HB_MAGIC || h->count > HB_MOST || h->packs > HB_PACKS ||
            !GetBytes(f, h->all, h->count * sizeof(HbName)) || h->sum != HbSum(h)) h->count = h->packs = 0;
        CloseHandle(f);
    }
    for (DWORD i = 0; i < h->count; i++) h->all[i].name[63] = 0;
    h->magic = HB_MAGIC;
    __sync();
    g_hb = h;
}
static void HbSave()
{
    HANDLE f = CreateFileA(GAMES_FILES "homebrew.dat", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    g_hb->sum = HbSum(g_hb);
    PutBytes(f, g_hb, HB_HEAD + g_hb->count * sizeof(HbName));       // cut off: the sum is wrong and all is asked again
    CloseHandle(f);
}
static void HbPut(const GameRec* g, const WCHAR* name)
{
    HbFile* h = g_hb;
    HbName* n = NULL;
    for (DWORD i = 0; i < h->count; i++) if (h->all[i].id == g->id) n = &h->all[i];      // another version in its place
    const bool more = !n;
    if (more) {
        if (h->count == HB_MOST) return;
        n = &h->all[h->count];
    }
    n->id = g->id;
    memcpy(n->name, name, sizeof(n->name));
    __sync();
    n->stamp = g->stamp;
    __sync();
    if (more) h->count++;
}

// "\XM360\XM360.xex" with a / in front: XM360. "/XeFTP.xex": XeFTP. "Group\Game": Game. second: the file's name, where it tells more
static void PlainName(char* to, const char* path, bool second)      // to: 80
{
    const char* name = strrchr(path, '\\');
    if (path[0] != '/') { Cat(to, name ? name + 1 : path); return; }
    const char* file = name ? name + 1 : path + 1;
    int n = name && !second ? (int)(name - path) - 1 : (int)strlen(file) - 4;
    if (n > 79) n = 79;
    memcpy(to, name && !second ? path + 1 : file, n);
    to[n] = 0;
}
void GameShown(WCHAR* to, const GameIndex* x, const GameRec* g)     // 64 characters
{
    const HbName* n = g->disc == HOMEBREW ? HbFind(g) : NULL;
    char plain[80];
    if (n && n->name[0]) { memcpy(to, n->name, sizeof(n->name)); return; }
    PlainName(plain, x->text + g->path, false);
    GameTitle(to, plain);
}
static bool PutIcon(GameRec* g, const BYTE* icon, DWORD length);
static bool AddIcon(GameIndex* x, GameRec* g, BYTE* icon, DWORD* length);

// ---- installed packages ----
// Content\0000000000000000 also has homebrew, as a demo (XeXMenu), an arcade game or a game on demand. Signature, licences and name tell nothing:
// those of games are changed as well. It is the program inside: the head of its default.xex is read by the rule for folders. Nothing is written
bool HomebrewPackage(DWORD title)
{
    const HbFile* h = g_hb;
    for (DWORD i = 0; h && i < h->packs; i++) if (h->pack[i] == title) return true;
    return false;
}
bool HomebrewThere()
{
    bool is = g_hb && g_hb->packs;
    GameIndex* x = is ? NULL : GamesGrab();
    for (int i = 0; x && !is && i < x->count; i++) is = x->games[i].disc == HOMEBREW && !x->games[i].hidden;
    GamesPut(x);
    return is;
}
struct Stfs { HANDLE f; DWORD base, tables; };      // tables: hash tables in one place, 1 or 2
static DWORD BlockAt(const Stfs& s, DWORD n)
{
    DWORD c = (n / 0xAA + 1) * s.tables;
    if (n >= 0xAA) c += (n / 0x70E4 + 1) * s.tables;
    if (n >= 0x70E4) c += s.tables;
    return s.base + (n + c) * 0x1000;
}
static DWORD NextBlock(const Stfs& s, DWORD n)
{
    BYTE e[24];
    if (s.tables == 2 || !ReadAt(s.f, BlockAt(s, n - n % 0xAA) - 0x1000 + n % 0xAA * 24, e, 24)) return n + 1;
    return e[21] << 16 | e[22] << 8 | e[23];
}
static BYTE HeadKind(const BYTE* h, DWORD size)     // of an xex: HOMEBREW, MAYBE or 0
{
    if (memcmp(h, "XEX2", 4) || !(B32(h + 4) & 1)) return 0;
    const DWORD count = B32(h + 20);
    DWORD media = 0, title = 0, res = 0;
    for (DWORD i = 0; i < count && i < 64; i++) {
        const DWORD key = B32(h + 24 + i * 8), at = B32(h + 28 + i * 8);
        if (at > size - 0x20) continue;
        if (key == 0x40006) { media = B32(h + at); title = B32(h + at + 12); }
        else if (key == 0x2FF) res = at;
    }
    if (media) return 0;
    char name[9];
    Hex8(name, title);
    bool own = false;
    for (DWORD i = 0, n = res ? (B32(h + res) - 4) / 16 : 0; i < n && res + 4 + (i + 1) * 16 <= size; i++) own |= !memcmp(h + res + 4 + i * 16, name, 8);
    return own && Published(title) ? MAYBE : HOMEBREW;
}
#define XEX_HEAD 0x10000
static int PackageKind(void* path, void* room)      // for Guarded. room: XEX_HEAD
{
    BYTE *b = (BYTE*)room, h[0x70];
    Stfs s;
    int kind = 0;
    s.f = CreateFileA((const char*)path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (s.f == INVALID_HANDLE_VALUE) return 0;
    if (ReadAt(s.f, 0, b, 4) && (!memcmp(b, "LIVE", 4) || !memcmp(b, "PIRS", 4) || !memcmp(b, "CON ", 4)) && ReadAt(s.f, 0x340, h, 0x70) && !B32(h + 0x14)) {
        const DWORD title = B32(h + 0x20);          // and no media id
        const BYTE* v = h + 0x39;                   // the volume: its file table
        if (h[0x6C]) kind = Published(title) ? 0 : HOMEBREW;        // a disc image: its files are elsewhere, only the id is left
        else {
            s.base = (B32(h) + 0xFFF) & ~0xFFF;
            s.tables = v[2] & 1 ? 1 : 2;
            DWORD at = v[5] | v[6] << 8 | v[7] << 16, start = 0, size = 0;
            for (DWORD k = v[3] | v[4] << 8, n = 0; n < k && n < 16 && !size; n++, at = NextBlock(s, at)) {
                if (!ReadAt(s.f, BlockAt(s, at), b, 0x1000)) break;
                for (const BYTE* e = b; e < b + 0x1000 && e[0x28] & 0x3F; e += 0x40)
                    if (e[0x28] == (e[0x28] & 0x40 | 11) && e[0x32] == 0xFF && !_strnicmp((const char*)e, "default.xex", 11)) {
                        start = e[0x2F] | e[0x30] << 8 | e[0x31] << 16;
                        size = B32(e + 0x34);
                        break;
                    }
            }
            DWORD got = 0;
            for (at = start; got < XEX_HEAD && got < size && ReadAt(s.f, BlockAt(s, at), b + got, 0x1000); got += 0x1000) at = NextBlock(s, at);
            if (got >= 0x1000) kind = HeadKind(b, got);
        }
    }
    CloseHandle(s.f);
    return kind;
}
static __forceinline void LookAtPackages(BYTE* room)        // room: XEX_HEAD
{
    char path[300];
    WIN32_FIND_DATAA tid, type, file;
    DWORD found[HB_PACKS], n = 0, seen = 0;
    char* top = Cat(path, ROOT "Content\\0000000000000000\\");
    Cat(top, "*");
    HANDLE ht = FindFirstFileA(path, &tid);
    if (ht == INVALID_HANDLE_VALUE || !g_hb) { if (ht != INVALID_HANDLE_VALUE) FindClose(ht); return; }
    do {
        if (!(tid.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || strlen(tid.cFileName) != 8) continue;
        char* in = Cat(Cat(top, tid.cFileName), "\\");
        const DWORD title = ParseHex8(tid.cFileName);
        bool is = false;
        Cat(in, "*");
        HANDLE hk = FindFirstFileA(path, &type);
        if (hk == INVALID_HANDLE_VALUE) continue;
        do {
            // what can be started: installed games, on demand, demos, arcade
            const DWORD k = strlen(type.cFileName) == 8 ? ParseHex8(type.cFileName) : 0;
            if (k != 0x4000 && k != 0x7000 && k != 0x80000 && k != 0xD0000) continue;
            char* name = Cat(Cat(in, type.cFileName), "\\");
            Cat(name, "*");
            HANDLE hf = FindFirstFileA(path, &file);
            if (hf == INVALID_HANDLE_VALUE) continue;
            do {
                if ((file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || strlen(file.cFileName) > 42 || !memcmp(file.cFileName, PREFIX, 6)) continue;
                Cat(name, file.cFileName);
                is = Guarded((Reader)PackageKind, path, room) == HOMEBREW;
                seen++;
                Sleep(1);
            } while (!is && FindNextFileA(hf, &file));
            FindClose(hf);
        } while (!is && FindNextFileA(hk, &type));
        FindClose(hk);
        if (is && n < HB_PACKS) found[n++] = title;
    } while (FindNextFileA(ht, &tid));
    FindClose(ht);
    LogNotify(0xE1000009, seen, n);                 // packages looked at, title ids with homebrew
    if (n == g_hb->packs && !memcmp(found, g_hb->pack, n * 4)) return;
    g_hb->packs = 0;                                // the dash may be reading it
    __sync();
    memset(g_hb->pack, 0, sizeof(g_hb->pack));
    memcpy(g_hb->pack, found, n * 4);
    __sync();
    g_hb->packs = n;
    HbSave();
    GamesIconLate();                                // the lists look again
}

// ---- asking ----
bool NetStart(char* ip);                    // ftp.cpp
void NetEnd();
int NetOpen(const char* host, WORD port, bool (*stop)(const void*), const void* what);         // cdinfo.cpp: these four
int NetRead(int socket, void* to, int size);
int NetWrite(int socket, const void* from, int size);
void NetClose(int socket);
void NetRandom(void* to, DWORD size);
static bool NoDash(const void*) { return !DashRunning(); }
static int UnityOpen(const char* host, int port) { return NetOpen(host, (WORD)port, NoDash, NULL); }
static void* __cdecl UnityAlloc(size_t n) { return malloc(n); }
static void __cdecl UnityFree(void* p) { free(p); }

static bool Unasked(const GameRec* g) { return !g->hidden && ((g->disc == HOMEBREW && !g->icon) || (g->disc >= MAYBE && g->disc != ORIGINAL && !HbFind(g))); }
static __forceinline void AskUnity(GameIndex* x, BYTE* icon)        // icon: THUMB_MAX. In the background, with home up
{
    static const UnityHost kHost = { UNITY_VERSION, UnityAlloc, UnityFree, UnityOpen, NetRead, NetWrite, NetClose, NetRandom };
    HANDLE module = NULL;
    UnityFn look = NULL;
    char ip[16];
    int i, asked = 0, found = 0;
    for (i = 0; i < x->count && !Unasked(&x->games[i]); i++) ;
    if (i == x->count || !g_hb) return;
    LONG r = XexLoadImage(UNITY_MODULE, 9, 0, &module);     // 9: as ripcd.xex
    if (r >= 0 && (r = XexGetProcedureAddress(module, 1, (void**)&look)) >= 0 && look && NetStart(ip)) {
        for (bool on = *ip != '-'; on && i < x->count; i++) {
            GameRec* g = &x->games[i];
            if (!Unasked(g)) continue;
            UnityHit hit;
            int is = UNITY_NONE;
            DWORD own;
            if (!g->icon) AddIcon(x, g, icon, &own);
            memset(&hit, 0, sizeof(hit));
            for (int k = 0; k < 2 && is == UNITY_NONE; k++) {
                const char* path = x->text + g->path;
                char name[80], first[80];
                PlainName(name, path, k != 0);
                PlainName(first, path, false);
                if (k && (path[0] != '/' || !_stricmp(name, first) || !_stricmp(name, "default"))) break;
                is = look(&kHost, name, g->disc == MAYBE ? g->title : g->media, &hit, icon);
            }
            asked++;
            if (is == UNITY_BUSY) break;                    // the next look through the folders asks again
            found += is;
            if (is == UNITY_NONE) { memset(&hit, 0, sizeof(hit)); }
            HbPut(g, hit.name);
            if (is == UNITY_FOUND) g->disc = HOMEBREW;
            if (g->icon) continue;                          // its own
            memset(icon + hit.iconLength, 0, THUMB_MAX - hit.iconLength);
            PutIcon(g, icon, hit.iconLength);
        }
        NetEnd();
    }
    if (module && r >= 0) XexUnloadImage(module);
    LogNotify(0xE1000008, asked ? asked : r, found);        // programs asked for, found
    if (!asked) return;
    HbSave();
    SaveGames(x);
    g_packsOld = true;
    GamesChanged();
    GamesIconLate();
}
