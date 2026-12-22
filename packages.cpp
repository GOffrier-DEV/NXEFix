// Fake NXE entries for the games in HDD:\Games (or the folder of Games= in nxefix.ini), in the style of Shortcut 360.
// Each game folder gets a header-only STFS package (type 0x7000) named PRISM_<hash of the folder name> under
// Content\0000000000000000\<title id>\00007000. The dash lists it as a game (see dashftp.cpp) with the game's own
// icon, and the launch hook starts the real default.xex. A package is written once; packages whose game is gone
// are deleted at the next boot or when the index has changed. The dash itself shows all games from the index in gameindex.inl; the packages, for the first
// MAX_GAMES, are what xam can list: the Guide's Quick Launch, also while a game runs.
#include "plugin.h"
#include "lzx.h"
#include <string.h>

struct KSTR { USHORT len, max; const char* buf; };
extern "C" {
    int KeGetCurrentProcessType();
    void RtlInitAnsiString(KSTR*, const char*);
    LONG ObCreateSymbolicLink(KSTR*, KSTR*);
    LONG KeDelayExecutionThread(int, int, LARGE_INTEGER*);
    DWORD ExCreateThread(HANDLE*, DWORD, DWORD*, void*, LPTHREAD_START_ROUTINE, void*, DWORD);
    VOID XeCryptAesKey(void* state, const BYTE* key);
    VOID XeCryptAesEcb(const void* state, const BYTE* in, BYTE* out, BOOL encrypt);
    VOID XeCryptAesCbc(const void* state, const BYTE* in, DWORD size, BYTE* out, BYTE* feedback, BOOL encrypt);
    VOID XeCryptSha(const BYTE* a, DWORD an, const BYTE* b, DWORD bn, const BYTE* c, DWORD cn, BYTE* out, DWORD outn);
}

#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define malloc(n) ((BYTE*)VirtualAlloc(NULL, (n), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))
#define free(p) do { if (p) VirtualFree((p), 0, MEM_RELEASE); } while (0)
#define ROOT      "PrsmP:\\"
#define PKG_SIZE  0xE000
#define MAX_GAMES 96
#define PREFIX    "PRISM_"
#define THUMB_MAX 0x4000

static const BYTE kDevKey[16] = { 0 };
static const BYTE kRetailKey[16] = { 0x20, 0xB1, 0x85, 0xA5, 0x9D, 0x28, 0xFD, 0xC3, 0x40, 0x58, 0x3F, 0xBB, 0x08, 0x96, 0xBF, 0x91 };

static DWORD B32(const BYTE* p) { return ((DWORD)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static void P32(BYTE* p, DWORD v) { p[0] = (BYTE)(v >> 24); p[1] = (BYTE)(v >> 16); p[2] = (BYTE)(v >> 8); p[3] = (BYTE)v; }
static const char kHex[] = "0123456789ABCDEF";
static void Hex8(char* o, DWORD v) { for (int i = 0; i < 8; i++) o[i] = kHex[(v >> (28 - 4 * i)) & 15]; o[8] = 0; }
static DWORD Fnv(const char* s) { DWORD h = 0x811C9DC6; for (; *s; ++s) { h ^= (BYTE)*s; h *= 0x01000193; } return h; }
static DWORD ParseHex8(const char* s)
{
    DWORD v = 0;
    for (int i = 0; i < 8; i++) { char c = s[i]; v = (v << 4) | (c >= 'A' ? (c - 'A' + 10) & 15 : c - '0'); }
    return v;
}
static char* Cat(char* d, const char* s) { while (*s) *d++ = *s++; *d = 0; return d; }
static void Sha(const BYTE* p, DWORD n, BYTE* out) { XeCryptSha(p, n, 0, 0, 0, 0, out, 20); }

// ---- reading the game's xex ----
struct Xex {
    HANDLE file;
    BYTE* hdr;
    BYTE disc;
    DWORD peoff, load, titleId, mediaId, nblocks, resVa, resSize;
    bool enc, flat, basic, lzx, started, have;       // flat: neither compressed nor cut into blocks
    bool failed;                                     // the disk (or no memory), not what is in the file
    DWORD winSize, firstBlock, imgSize;              // LZX: window size, size of the first block, size of the image
    DWORD cpos, cs, bend, bnext, imgNext, cacheOff;  // LZX stream position: next chunk, its size, block end, next block's size, next image offset, offset of the cached chunk
    LzxCtx* lz; BYTE* lzWin; BYTE* lzBuf; const BYTE* cache;
    const BYTE* blocks;
    const BYTE* key;                                 // the file's, encrypted
    BYTE* ahead; DWORD aheadAt, aheadSize;           // AHEAD bytes of the file, and behind them room to decrypt into
    __declspec(align(16)) BYTE state[512];
};

static BYTE* AllocA(DWORD n) { return malloc(n); }       // pages: aligned for the crypto routines
static void FreeA(BYTE* p) { free(p); }

static bool ReadAt(HANDLE f, DWORD off, BYTE* out, DWORD n)
{
    DWORD got = 0;
    return SetFilePointer(f, off, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER && ReadFile(f, out, n, &got, NULL) && got == n;
}

// a compressed image is read in pieces of some bytes up to 32 KB, one behind the other
#define AHEAD 0x10000
#define PIECE 0x10040
static bool ReadRaw(Xex& x, DWORD off, BYTE* out, DWORD n)
{
    if (!x.ahead) {
        x.ahead = AllocA(AHEAD + 2 * PIECE);
        x.aheadSize = 0;
        if (!x.ahead) { x.failed = true; return false; }
    }
    while (n) {
        if (off < x.aheadAt || off - x.aheadAt >= x.aheadSize) {
            if (n >= AHEAD) return ReadAt(x.file, off, out, n);
            x.aheadAt = off;
            if (SetFilePointer(x.file, off, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER || !ReadFile(x.file, x.ahead, AHEAD, &x.aheadSize, NULL)) { x.aheadSize = 0; x.failed = true; }
            if (!x.aheadSize) return false;
        }
        DWORD c = x.aheadSize - (off - x.aheadAt);
        if (c > n) c = n;
        memcpy(out, x.ahead + (off - x.aheadAt), c);
        out += c; off += c; n -= c;
    }
    return true;
}

// n bytes of the file at fileOff, decrypted with the image's CBC chain (the block before gives the IV)
static bool ReadFile2(Xex& x, DWORD fileOff, BYTE* out, DWORD n)
{
    if (!x.enc) return ReadRaw(x, fileOff, out, n);
    DWORD a = x.peoff + ((fileOff - x.peoff) & ~15u), lead = fileOff - a, total = (lead + n + 15) & ~15u;
    __declspec(align(16)) BYTE iv[16];
    memset(iv, 0, 16);
    if (a > x.peoff && !ReadRaw(x, a - 16, iv, 16)) return false;
    if (!x.ahead && !ReadRaw(x, a, iv, 0)) return false;
    BYTE* buf = total <= PIECE ? x.ahead + AHEAD : AllocA(total * 2);
    if (!buf) return false;
    bool ok = ReadRaw(x, a, buf, total);
    if (ok) {
        XeCryptAesCbc(x.state, buf, total, buf + total, iv, FALSE);
        memcpy(out, buf + total + lead, n);
    }
    if (total > PIECE) FreeA(buf);
    return ok;
}

// ---- LZX images: blocks of {next block size, sha1} + chunks of {u16 size, data}, each chunk is one 0x8000 frame ----
static bool LzxBlockAt(Xex& x, DWORD p, DWORD size)
{
    BYTE h[4];
    if (p + size < p || !ReadFile2(x, p, h, 4)) return false;
    x.bnext = B32(h); x.bend = p + size; x.cpos = p + 24;
    return true;
}

static bool LzxLoadCs(Xex& x)
{
    x.cs = 0;
    if (x.cpos + 2 > x.bend) return true;
    BYTE h[2];
    if (!ReadFile2(x, x.cpos, h, 2)) return false;
    x.cs = (h[0] << 8) | h[1];
    return true;
}

static bool LzxRewind(Xex& x)
{
    x.started = true; x.have = false; x.imgNext = 0;
    if (!LzxInit(x.lz, x.lzWin, x.winSize)) return false;
    return x.firstBlock >= 24 && LzxBlockAt(x, x.peoff, x.firstBlock) && LzxLoadCs(x);
}

static bool LzxNext(Xex& x)
{
    while (!x.cs) {                                    // block finished: the next one starts where this one ends
        if (!x.bnext) return false;
        DWORD p = x.bend, sz = x.bnext;
        if (sz < 24 || !LzxBlockAt(x, p, sz) || !LzxLoadCs(x)) return false;
    }
    if (x.cs > 0x10000) return false;
    if (!ReadFile2(x, x.cpos + 2, x.lzBuf, x.cs)) return false;
    if (x.imgNext >= x.imgSize) return false;
    DWORD len = x.imgSize - x.imgNext;                 // the last frame can be short
    if (len > 0x8000) len = 0x8000;
    const BYTE* r = LzxChunk(x.lz, x.lzBuf, x.cs, len);
    if (!r) return false;
    if (x.lz->e8Size) {                                // not in the window: later matches need it as it is
        memcpy(x.lzBuf, r, len);
        LzxE8(x.lzBuf, len, x.imgNext, x.lz->e8Size);
        r = x.lzBuf;
    }
    x.cache = r; x.have = true; x.cacheOff = x.imgNext; x.imgNext += 0x8000;
    x.cpos += 2 + x.cs;
    return LzxLoadCs(x);
}

// n bytes at image offset imgOff (the basic-compression block list maps it to the file)
static bool ReadImage(Xex& x, DWORD imgOff, BYTE* out, DWORD n)
{
    if (x.lzx) {
        if (!x.lz || imgOff > x.imgSize || n > x.imgSize - imgOff) return false;
        if (!x.started || (x.have && imgOff < x.cacheOff)) { if (!LzxRewind(x)) return false; }
        while (n) {
            while (!x.have || imgOff >= x.cacheOff + 0x8000) { if (!LzxNext(x)) return false; }
            DWORD c = x.cacheOff + 0x8000 - imgOff;
            if (c > n) c = n;
            memcpy(out, x.cache + (imgOff - x.cacheOff), c);
            out += c; n -= c; imgOff += c;
        }
        return true;
    }
    if (x.flat) return imgOff <= x.imgSize && n <= x.imgSize - imgOff && ReadFile2(x, x.peoff + imgOff, out, n);
    if (!x.basic) return false;
    DWORD img = 0, file = x.peoff;
    for (DWORD i = 0; i < x.nblocks && n; i++) {
        DWORD d = B32(x.blocks + i * 8), z = B32(x.blocks + i * 8 + 4);
        if (imgOff < img + d) {
            DWORD c = img + d - imgOff;
            if (c > n) c = n;
            if (!ReadFile2(x, file + (imgOff - img), out, c)) return false;
            out += c; n -= c; imgOff += c;
        }
        if (n && imgOff >= img + d && imgOff < img + d + z) {
            DWORD c = img + d + z - imgOff;
            if (c > n) c = n;
            memset(out, 0, c);
            out += c; n -= c; imgOff += c;
        }
        img += d + z;
        file += d;
    }
    return n == 0;
}

static void SetKey(Xex& x, const BYTE* key)
{
    __declspec(align(16)) BYTE session[16];
    __declspec(align(16)) BYTE fk[16];
    memcpy(fk, x.key, 16);
    __declspec(align(16)) BYTE rk[16];
    memcpy(rk, key, 16);
    XeCryptAesKey(x.state, rk);
    XeCryptAesEcb(x.state, fk, session, FALSE);
    XeCryptAesKey(x.state, session);
    x.started = false;
}

static int ReadXex(const char* path, Xex& x)
{
    memset(&x, 0, sizeof(x));
    x.file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (x.file == INVALID_HANDLE_VALUE) return false;
    BYTE h[24];
    if (!ReadAt(x.file, 0, h, 24) || memcmp(h, "XEX2", 4)) return false;
    x.peoff = B32(h + 8);
    if (x.peoff < 0x200 || x.peoff > 0x10000) return false;
    x.hdr = (BYTE*)malloc(x.peoff);
    if (!x.hdr || !ReadAt(x.file, 0, x.hdr, x.peoff)) return false;
    DWORD sec = B32(x.hdr + 0x10), count = B32(x.hdr + 0x14);
    if (sec > x.peoff - 0x160 || count > 64 || 0x18 + count * 8 > x.peoff) return false;
    x.imgSize = B32(x.hdr + sec + 4);
    x.load = B32(x.hdr + sec + 0x110);
    DWORD res = 0;
    for (DWORD i = 0; i < count; i++) {
        DWORD key = B32(x.hdr + 0x18 + i * 8), val = B32(x.hdr + 0x1C + i * 8);
        if (val > x.peoff - 0x20) continue;
        if (key == 0x40006) { x.mediaId = B32(x.hdr + val); x.titleId = B32(x.hdr + val + 0xC); x.disc = x.hdr[val + 0x12]; }      // XEX_EXECUTION_ID
        else if (key == 0x3FF && !x.lzWin && !x.blocks) {
            x.enc = (B32(x.hdr + val + 4) >> 16) == 1;
            x.flat = (B32(x.hdr + val + 4) & 0xFFFF) == 0;
            x.basic = (B32(x.hdr + val + 4) & 0xFFFF) == 1;
            if ((B32(x.hdr + val + 4) & 0xFFFF) == 2 && B32(x.hdr + val) >= 0x24) {
                x.lzx = true; x.winSize = B32(x.hdr + val + 8); x.firstBlock = B32(x.hdr + val + 12);
                if (x.winSize < 0x8000 || x.winSize > 0x100000) return false;
                x.lzWin = (BYTE*)malloc(x.winSize + 0x10100 + sizeof(LzxCtx));
                if (!x.lzWin) return false;
                x.lzBuf = x.lzWin + x.winSize; x.lz = (LzxCtx*)(x.lzBuf + 0x10100);
                continue;
            }
            x.blocks = x.hdr + val + 8;
            if (B32(x.hdr + val) < 8) return false;
            x.nblocks = (B32(x.hdr + val) - 8) / 8;
            if (x.nblocks > (x.peoff - val - 8) / 8) return false;
        }
        else if (key == 0x2FF) res = val;
    }
    if (!x.titleId) return false;
    if (x.enc) {
        x.key = x.hdr + sec + 0x150;
        SetKey(x, kRetailKey);
    }
    if (res) {
        char name[9];
        Hex8(name, x.titleId);
        DWORD n = (B32(x.hdr + res) - 4) / 16;
        for (DWORD i = 0; i < n && res + 4 + (i + 1) * 16 <= x.peoff; i++) {
            const BYTE* e = x.hdr + res + 4 + i * 16;
            if (!memcmp(e, name, 8)) { x.resVa = B32(e + 8); x.resSize = B32(e + 12); break; }
        }
    }
    return true;
}

static void CloseXex(Xex& x)
{
    if (x.file != INVALID_HANDLE_VALUE && x.file) CloseHandle(x.file);
    free(x.hdr);
    free(x.lzWin);
    free(x.ahead);
}

// the title's icon from its XDBF resource: namespace 2, id 0x8000; returns its size (0 when there is none)
static DWORD TitleIcon(Xex& x, BYTE* out, bool* wrong)    // wrong: this isn't the resource, the key may be another
{
    if (!x.resVa || x.resVa < x.load) return 0;
    DWORD base = x.resVa - x.load;
    BYTE h[24];
    if (!ReadImage(x, base, h, 24) || memcmp(h, "XDBF", 4)) { *wrong = true; return 0; }
    DWORD tableLen = B32(h + 8), count = B32(h + 12), freeLen = B32(h + 16);
    if (!count || count > 2000) return 0;
    BYTE* t = (BYTE*)malloc(count * 18);
    if (!t) { x.failed = true; return 0; }
    DWORD size = 0;
    if (ReadImage(x, base + 24, t, count * 18)) {
        for (DWORD i = 0; i < count; i++) {
            const BYTE* e = t + i * 18;
            if (e[0] == 0 && e[1] == 2 && B32(e + 2) == 0 && B32(e + 6) == 0x8000) {
                DWORD off = B32(e + 10), len = B32(e + 14);
                if (len && len <= THUMB_MAX && ReadImage(x, base + 24 + tableLen * 18 + freeLen * 8 + off, out, len)) size = len;
                break;
            }
        }
    }
    free(t);
    return size;
}

static int ReadIcon(Xex& x, BYTE* out)
{
    bool wrong = false;
    DWORD size = TitleIcon(x, out, &wrong);
    if (!wrong || !x.enc) return size;
    SetKey(x, kDevKey);                             // made for a development kit
    return TitleIcon(x, out, &wrong);
}

// "no" also when the file is too much for them. CloseXex in any case
static bool OpenXex(const char* path, Xex& x) { return Guarded((Reader)ReadXex, (void*)path, &x) != 0; }
static DWORD TitleIcon(Xex& x, BYTE* out)     { return Guarded((Reader)ReadIcon, &x, out); }

// ---- writing the package ----
void GameTitle(WCHAR* to, const char* s)            // 64 characters. A folder's name is UTF-8, as FTP sends it, or Latin-1 when it isn't
{
    int k = 0;
    bool utf = true;
    for (int pass = 0; pass < 2; pass++) {
        k = 0;
        for (const BYTE* p = (const BYTE*)s; *p && k < 63; ) {
            DWORD c = *p++;
            if (utf && c >= 0x80) {
                int more = c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 0;
                if (!more) utf = false;
                c &= 0x3F >> more;
                for (; more && utf; more--) if ((*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 63); else utf = false;
                if (!utf) break;
                if (c >= 0x10000) c = '?';
            }
            to[k++] = (WCHAR)c;
        }
        if (utf) break;                             // else once more, byte by byte
    }
    to[k] = 0;
}
static void PutName(BYTE* at, const char* s)        // UTF-16BE, 0x80 bytes
{
    WCHAR w[64];
    GameTitle(w, s);
    for (int i = 0; w[i]; i++) { at[i * 2] = (BYTE)(w[i] >> 8); at[i * 2 + 1] = (BYTE)w[i]; }
}

// The end of the second picture's room: a picture never gets there. A package without it, or made from another default.xex, is made again
#define MARK    0x9712
#define MARK_IS 0x50525332
#define NEW_THUMB (THUMB_MAX - 8)
static DWORD Stamp(const char* path);
static void GamesSettings(char* root);
static DWORD Marked(const char* name, DWORD v)      // names with other letters looked wrong in packages of before
{
    while (*name && (BYTE)*name < 0x80) name++;
    return *name ? v ^ 0x55544638 : v;
}
static void BuildPackage(BYTE* t, const char* name, DWORD titleId, DWORD mediaId, const BYTE* icon, DWORD iconLen, DWORD stamp)
{
    memset(t, 0, PKG_SIZE);
    memcpy(t, "LIVE", 4);
    memset(t + 0x22C, 0xFF, 8);                     // license: unrestricted
    P32(t + 0x340, 0xAD0E);
    P32(t + 0x344, 0x7000);                         // content type
    P32(t + 0x348, 2);
    P32(t + 0x350, 0x2000);
    P32(t + 0x354, mediaId);
    P32(t + 0x360, titleId);
    t[0x379] = 0x24;                                // volume descriptor: one file table block
    t[0x37B] = 1;
    t[0x37C] = 1;
    P32(t + 0x395, 2);
    PutName(t + 0x411, name);
    PutName(t + 0x1691, name);
    P32(t + MARK, MARK_IS);
    P32(t + MARK + 4, stamp);
    if (iconLen && iconLen <= NEW_THUMB) {
        P32(t + 0x1712, iconLen);
        P32(t + 0x1716, iconLen);
        memcpy(t + 0x171A, icon, iconLen);
        memcpy(t + 0x571A, icon, iconLen);
    }
    BYTE* f = t + 0xC000;                           // file table: default.xex, one empty block
    memcpy(f, "default.xex", 11);
    f[0x28] = 0x40 | 11;
    f[0x29] = 1; f[0x2C] = 1; f[0x2F] = 1;          // allocated, used, start block (little endian)
    f[0x32] = f[0x33] = 0xFF;
    P32(f + 0x34, 0x1000);
    BYTE* h = t + 0xB000;                           // hash table: block 0 is the file table, block 1 the file
    Sha(f, 0x1000, h);
    h[20] = 0x80; h[21] = h[22] = h[23] = 0xFF;
    Sha(t + 0xD000, 0x1000, h + 24);
    h[44] = 0x80; h[45] = h[46] = h[47] = 0xFF;
    Sha(h, 0x1000, t + 0x381);
    Sha(t + 0x344, 0xB000 - 0x344, t + 0x32C);
}

static bool Exists(const char* path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

struct Game { DWORD hash, stamp; FILETIME created; bool have; char name[71]; };
static Game* g_games;                               // the dash's memory, while MakePackages runs
static int g_count;
static int g_made;
static char g_packRoot[80];                         // the games folder g_games was read from
static void PackPath(char* path, const char* name) { Cat(Cat(Cat(Cat(path, g_packRoot), "\\"), name), "\\default.xex"); }

static void Dirs(char* path, DWORD titleId)         // ROOT Content\0000000000000000\<tid>\00007000\ ; returns the end
{
    char* p = Cat(path, ROOT "Content\\0000000000000000\\");
    Hex8(p, titleId);
    p += 8;
    *p = 0;
    CreateDirectoryA(path, NULL);
    p = Cat(p, "\\00007000");
    CreateDirectoryA(path, NULL);
    *p++ = '\\';
    *p = 0;
}

// A package's date is the folder's, as in the dash: the Guide's "recent" are those of the last 28 days, the latest first (913F7FB8, 913F7418)
static void PutDate(const char* path, const Game& g)
{
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    SetFileTime(f, &g.created, NULL, NULL);
    CloseHandle(f);
}
static void Create(Game& g)
{
    char path[300];
    Xex x;
    BYTE* pkg = NULL;
    BYTE* icon = NULL;
    char* p;
    PackPath(path, g.name);
    if (!OpenXex(path, x)) goto done;
    pkg = (BYTE*)malloc(PKG_SIZE);
    icon = (BYTE*)malloc(THUMB_MAX);
    if (!pkg || !icon) goto done;
    {
        DWORD len = TitleIcon(x, icon);
        if (x.failed) goto done;                    // without its picture for ever
        BuildPackage(pkg, g.name, x.titleId, x.mediaId, icon, len, Marked(g.name, g.stamp));
        p = path;
        Dirs(path, x.titleId);
        p = path + strlen(path);
        p = Cat(p, PREFIX);
        Hex8(p, g.hash);
        HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD wrote;
            if (!WriteFile(f, pkg, PKG_SIZE, &wrote, NULL) || wrote != PKG_SIZE) { CloseHandle(f); DeleteFileA(path); }
            else {
                CloseHandle(f);
                PutDate(path, g);
                // tell the dash's content manager (xam's change notification, event 0 = created)
                char dev[320];
                char* q = Cat(dev, "\\Device\\Harddisk0\\Partition1\\");
                Cat(q, path + 7);
                ((void (*)(int, const char*))0x81684E90)(0, dev);
                g_made++;
            }
        }
    }
done:
    CloseXex(x);
    free(pkg);
    free(icon);
}

// remember the packages that are already there; when the whole games folder was read, delete those whose game is gone
static void Sweep(bool all)
{
    char pattern[300], path[300];
    WIN32_FIND_DATAA tid, file;
    HANDLE ht = FindFirstFileA(ROOT "Content\\0000000000000000\\*", &tid);
    if (ht == INVALID_HANDLE_VALUE) return;
    do {
        if (!(tid.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || tid.cFileName[0] == '.') continue;
        char* p = Cat(pattern, ROOT "Content\\0000000000000000\\");
        p = Cat(p, tid.cFileName);
        p = Cat(p, "\\00007000\\");
        char* dir = p;
        Cat(p, "*");
        HANDLE hf = FindFirstFileA(pattern, &file);
        if (hf == INVALID_HANDLE_VALUE) continue;
        do {
            // only what Create can have written: PRISM_ + 8 hex digits, never larger than a package
            if (memcmp(file.cFileName, PREFIX, 6) || strlen(file.cFileName) != 14 || (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                file.nFileSizeHigh || file.nFileSizeLow > PKG_SIZE) continue;
            DWORD hash = ParseHex8(file.cFileName + 6);
            char hex[9];
            Hex8(hex, hash);
            if (strcmp(hex, file.cFileName + 6)) continue;
            int i = 0;
            while (i < g_count && g_games[i].hash != hash) i++;
            // a short one was cut off while it was written: Create writes it again
            memcpy(path, pattern, dir - pattern);
            Cat(path + (dir - pattern), file.cFileName);
            if (i < g_count) {
                BYTE mark[8];
                HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
                bool good = f != INVALID_HANDLE_VALUE && file.nFileSizeLow == PKG_SIZE && ReadAt(f, MARK, mark, 8) && B32(mark) == MARK_IS && B32(mark + 4) == Marked(g_games[i].name, g_games[i].stamp);
                if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
                if (good) {
                    g_games[i].have = true;
                    if (memcmp(&file.ftCreationTime, &g_games[i].created, 8)) PutDate(path, g_games[i]);
                    continue;
                }
            } else if (!all) continue;
            DeleteFileA(path);
        } while (FindNextFileA(hf, &file));
        FindClose(hf);
    } while (FindNextFileA(ht, &tid));
    FindClose(ht);
}

static void Link()                                  // ROOT; goes away with the title that made it
{
    KSTR link, device;
    RtlInitAnsiString(&link, "\\??\\PrsmP:");
    RtlInitAnsiString(&device, "\\Device\\Harddisk0\\Partition1");
    ObCreateSymbolicLink(&link, &device);
    RtlInitAnsiString(&link, "\\System??\\PrsmP:");       // the Guide's thread is a system one: it looks here
    ObCreateSymbolicLink(&link, &device);
}

static bool Hidden(DWORD id);
static volatile LONG g_making;                      // after a slow disk the first run and one for a changed index can meet
static volatile bool g_packsOld;                    // the index has changed since. Outlives the dash, as the saved index does
static DWORD WINAPI MakePackages(LPVOID)
{
    if (InterlockedCompareExchange(&g_making, 1, 0)) return 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);     // a CD's reader and the pictures on screen go first
    g_packsOld = false;
    int count = 0;
    bool all = true;
    WIN32_FIND_DATAA fd;
    DWORD error;
    char path[300];
    g_made = g_count = 0;
    if ((g_games = (Game*)malloc(MAX_GAMES * sizeof(Game))) != NULL) {
        GamesSettings(path);                        // a launch can be reading g_packRoot
        if (strcmp(path, g_packRoot)) Cat(g_packRoot, path);
        Cat(Cat(path, g_packRoot), "\\*");
        HANDLE h = FindFirstFileA(path, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.' || strlen(fd.cFileName) > 70) continue;
                if (count == MAX_GAMES) continue;
                PackPath(path, fd.cFileName);
                DWORD stamp = Stamp(path);
                if (!stamp && (error = GetLastError()) != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) all = false;
                if (stamp) {
                    g_games[count].hash = Fnv(fd.cFileName);
                    g_games[count].stamp = stamp;
                    g_games[count].created = fd.ftCreationTime;
                    g_games[count].have = false;
                    Cat(g_games[count].name, fd.cFileName);
                    count++;
                }
            } while (FindNextFileA(h, &fd));
            error = GetLastError();
            FindClose(h);
        } else error = GetLastError();
        g_count = count;
        // after a read error the list isn't complete: no reason to delete anything
        Sweep(all && (error == ERROR_NO_MORE_FILES || error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND));
        for (int i = 0; i < g_count; i++)
            if (!g_games[i].have && !Hidden(g_games[i].hash)) Create(g_games[i]);
        free(g_games);
        g_games = NULL;
    }
    LogNotify(0xE1000001, g_count, g_made);         // games, packages written
    InterlockedExchange(&g_making, 0);
    return 0;
}

static volatile bool g_finished;                    // Generate got to its end
// 0 not run, 1 running, 2 done. Whoever comes first starts it; without an index the lists wait until the packages are there.
static volatile LONG g_state;
static void Generate()
{
    LARGE_INTEGER delay;
    Link();
    delay.QuadPart = -10000000;                     // 1 s
    for (int i = 0; !Exists(ROOT "Content"); i++) {     // a slow disk: music and Guide start when it comes
        if (i == 15) g_state = 2;                   // but nobody waits for it any more
        KeDelayExecutionThread(0, FALSE, &delay);
    }
    MusicStart();                                   // they don't need the packages, which can take minutes
    GuideStart();
    MakePackages(NULL);
}

static void PackagesAgain();

#include "gameindex.inl"

static volatile DWORD g_worker;
static DWORD WINAPI Worker(LPVOID)
{
    Generate();
    g_finished = true;
    g_worker = 0;
    g_state = 2;
    return 0;
}
static void PackagesAgain()                          // the index has changed: Quick Launch shows the packages
{
    if (g_state == 2 && !g_making) RunThread(MakePackages, 5);
}
void PackagesBegin()
{
    GamesStart();
    if (g_state || InterlockedCompareExchange(&g_state, 1, 0)) return;
    LogNotify(0xE1000000, 0, 0);
    // a worker does the file work: the dash's own thread can't
    DWORD id;
    HANDLE t = CreateThread(NULL, 0x10000, Worker, NULL, CREATE_SUSPENDED, &id);
    if (!t) { g_state = 2; return; }
    g_worker = id;
    XSetThreadProcessor(t, 5);                      // else where its maker runs, which can be the thread that draws
    ResumeThread(t);
    CloseHandle(t);
}
void PackagesStart()
{
    if (GetCurrentThreadId() == g_worker) return;
    PackagesBegin();
    GamesReady(3000);
    GameIndex* x = GamesGrab();
    GamesPut(x);
    if (x) return;                                  // the games come from the index
    for (int i = 0; i < 2000 && g_state == 1 && !g_index; i++) Sleep(10);
    if (g_state == 1 && !g_index) g_state = 2;                  // it goes on, but nobody waits for it any more
}

// a new dash is starting: a run its predecessor didn't live to finish starts over, also one PackagesStart gave up waiting for
void PackagesReset()
{
    if (g_making) g_packsOld = true;                // it ended in the middle
    g_making = 0;
    if (g_state) { g_worker = 0; g_state = g_finished ? 2 : 0; }    // 1 with the work done: it ended before it could say so
}

// A launch ends the title that is running, also when there is nothing to start. xam looks first (816EFED0) and gives an error. The Guide shows it;
// the library shows "Can't Play Game" for every launch that comes back, whatever this returns (92278F80). "false" would have the dash start the package, which has only an empty default.xex
static bool NotStarted() { return KeGetCurrentProcessType() != 2; }
static bool StartGame(const char* path, DWORD flags)
{
    Link();                                         // Generate ran once, maybe in an earlier run of the dash
    if (!Exists(path)) {
        DWORD error = GetLastError();
        if ((error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) && Exists(ROOT "Content")) {       // the disk is there, the game isn't
            LogNotify(0xE1000007, error, 0);
            g_rescan = true;
            return NotStarted();
        }
    }
    // XLaunchNewImage never comes back: it ends with the title it was called in. The Guide's thread isn't the title's
    if (KeGetCurrentProcessType() == 2) return ((LONG (*)(const char*, DWORD))0x816A1820)(path, flags) >= 0;     // 420 XamLoaderLaunchTitle
    XLaunchNewImage(path, 0);
    return true;
}

// the dash is launching one of our packages: start the game folder it stands for
bool PackageLaunch(const char* name, DWORD flags)       // flags: XamLoaderLaunchTitle's, from the Guide only
{
    if (memcmp(name, PREFIX, 6) || strlen(name) != 14) return false;
    DWORD want = ParseHex8(name + 6);
    GameIndex* x = GamesGrab();
    const GameRec* g = GamesFind(x, want);
    if (g) {
        char path[300];
        GamePath(path, x, g);
        GamesPut(x);
        return StartGame(path, flags);
    }
    GamesPut(x);
    // the index is the dash's: in a game, and before it is there, the folder itself tells which one it is
    char path[300], game[71];
    WIN32_FIND_DATAA fd;
    Link();
    if (!g_packRoot[0]) { GamesSettings(path); Cat(g_packRoot, path); }     // a game was first after power-on
    Cat(Cat(path, g_packRoot), "\\*");
    HANDLE h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) return NotStarted();
    game[0] = 0;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && strlen(fd.cFileName) <= 70 && Fnv(fd.cFileName) == want) Cat(game, fd.cFileName);
    } while (!game[0] && FindNextFileA(h, &fd));
    FindClose(h);
    // not a \Device path: XLaunchNewImage makes xam drop any path starting with a backslash and boot the
    // default dash instead (0x816A0E5C)
    if (game[0]) {
        PackPath(path, game);
        return StartGame(path, flags);
    }
    return NotStarted();
}
