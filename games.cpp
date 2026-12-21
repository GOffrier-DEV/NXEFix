// Folder games (Hdd1:\Games\<folder>\default.xex or default.xbe) listed in the dash's own Game Library.
// Everything lives in title memory, so nothing but this code stays resident while a game runs.
#include "plugin.h"

struct KSTR { USHORT len, max; const char* buf; };
extern "C"
{
    void RtlInitAnsiString(KSTR*, const char*);
    LONG ObCreateSymbolicLink(KSTR*, KSTR*);
    LONG NtAllocateVirtualMemory(void**, DWORD*, DWORD, DWORD, DWORD);
    void ExAcquireReadWriteLockShared(void*);
    void ExAcquireReadWriteLockExclusive(void*);
    void ExReleaseReadWriteLock(void*);
}

// dash.xex 9199: its XEX reader, content list and xam import thunks.
typedef void (*ReaderCall)(void*);
typedef LONG (*ReaderLoad)(void*, const char*);
typedef LONG (*ReaderUnpack)(void*);
typedef LONG (*ReaderInfo)(void*, DWORD*, DWORD*, BYTE*, DWORD*, DWORD*);
typedef int (*FindContent)(void*, const void*);
typedef void (*AddContent)(void*, const void*);
typedef DWORD (*GetMetaData)(const void*, void*, void*);
typedef DWORD (*LaunchContent)(const void*, const char*);

#define READER_INIT   ((ReaderCall)0x922042F8)
#define READER_FREE   ((ReaderCall)0x92204330)
#define READER_LOAD   ((ReaderLoad)0x92204818)
#define READER_UNPACK ((ReaderUnpack)0x92204AC0)
#define READER_INFO   ((ReaderInfo)0x92204C48)
#define FIND_CONTENT  ((FindContent)0x921FFDC8)
#define ADD_CONTENT   ((AddContent)0x92202138)
#define GET_METADATA  ((GetMetaData)0x92741794)
#define LAUNCH        ((LaunchContent)0x92741274)

#define MAXGAMES 96
#define METASIZE 0x93D6

struct Game { char folder[43]; BYTE xbe; DWORD title, thumbSize; BYTE* thumb; WCHAR name[64]; };
struct Table { DWORD count; Game game[MAXGAMES]; DWORD reader[128]; BYTE scratch[0x4000]; };
static Table* s_table;   // NULL until scanned

static void* Alloc(DWORD size)
{
    void* p = NULL;
    return NtAllocateVirtualMemory(&p, &size, MEM_COMMIT, PAGE_READWRITE, 0) >= 0 ? p : NULL;
}

static char* Add(char* to, const char* text)
{
    while ((*to = *text++) != 0) to++;
    return to;
}

static void GamePath(char* out, const char* root, const Game& g)
{
    char* p = Add(Add(Add(out, root), "Games\\"), g.folder);
    Add(p, g.xbe ? "\\default.xbe" : "\\default.xex");
}

static DWORD ReadAt(HANDLE file, DWORD at, void* to, DWORD size)
{
    DWORD got = 0;
    if (SetFilePointer(file, at, NULL, FILE_BEGIN) != at || !ReadFile(file, to, size, &got, NULL)) return 0;
    return got;
}

static DWORD Le32(const BYTE* p) { return p[0] | p[1] << 8 | p[2] << 16 | (DWORD)p[3] << 24; }

// Title name, ID and icon from the XDBF inside the executable, as the dash reads them for a disc.
static void ReadXexInfo(Game& g)
{
    char path[128];
    GamePath(path, "\\Device\\Harddisk0\\Partition1\\", g);

    DWORD* reader = s_table->reader;
    DWORD xdbf = 0, xdbfSize = 0, a5 = 0, a6 = 0;
    BYTE execId[24];
    READER_INIT(reader);
    // The reader reports success without loading files of 64MB and up: reader[98] stays 0.
    if (READER_LOAD(reader, path) >= 0 && reader[98] && READER_UNPACK(reader) >= 0 &&
        READER_INFO(reader, &xdbf, &xdbfSize, execId, &a5, &a6) >= 0)
    {
        g.title = *(DWORD*)(execId + 12);
        DWORD size = sizeof(s_table->scratch);
        DWORD args[6] = { xdbf, xdbfSize, 64, (DWORD)g.name, (DWORD)&size, (DWORD)s_table->scratch };
        if ((LONG)XMsgStartIORequest((HXAMAPP)0xFB, 0xB003C, NULL, args, sizeof(args)) >= 0 &&
            size && size <= sizeof(s_table->scratch) && (g.thumb = (BYTE*)Alloc(size)) != NULL)
        {
            memcpy(g.thumb, s_table->scratch, size);
            g.thumbSize = size;
        }
    }
    READER_FREE(reader);
}

// The title ID alone, from the unencrypted XEX headers.
static void ReadXexId(Game& g, HANDLE file)
{
    BYTE* h = s_table->scratch;
    DWORD got = ReadAt(file, 0, h, 0x1000);
    if (got < 0x18 || memcmp(h, "XEX2", 4)) return;
    DWORD count = *(DWORD*)(h + 0x14);
    for (DWORD i = 0; i < count && 0x20 + i * 8 <= got; i++)
    {
        const DWORD* entry = (const DWORD*)(h + 0x18 + i * 8);
        if (entry[0] != 0x00040006) continue;
        DWORD id;
        if (ReadAt(file, entry[1] + 12, &id, 4) == 4) g.title = id;
        return;
    }
}

static void ReadXbe(Game& g, HANDLE file)
{
    BYTE* h = s_table->scratch;
    if (ReadAt(file, 0, h, 0x11C) != 0x11C || memcmp(h, "XBEH", 4)) return;
    DWORD certificate = Le32(h + 0x118) - Le32(h + 0x104);
    if (ReadAt(file, certificate, h, 0x5C) != 0x5C) return;
    g.title = Le32(h + 8);
    for (int i = 0; i < 40; i++) g.name[i] = (WCHAR)(h[0xC + i * 2] | h[0xD + i * 2] << 8);
}

static void AddGame(const char* folder)
{
    Game& g = s_table->game[s_table->count];
    Add(g.folder, folder);

    char path[128];
    for (g.xbe = 0; g.xbe < 2; g.xbe++)
    {
        GamePath(path, "PrsmG:\\", g);
        HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (file == INVALID_HANDLE_VALUE) continue;

        if (g.xbe) ReadXbe(g, file);
        else
        {
            ReadXexInfo(g);
            if (!g.title) ReadXexId(g, file);
        }
        CloseHandle(file);

        g.name[63] = 0;
        if (!g.name[0])
            for (int i = 0; g.folder[i]; i++) g.name[i] = (BYTE)g.folder[i];
        s_table->count++;
        return;
    }
}

static void Scan()
{
    s_table = (Table*)Alloc(sizeof(Table));
    if (!s_table) return;

    KSTR link, device;
    RtlInitAnsiString(&link, "\\??\\PrsmG:");
    RtlInitAnsiString(&device, "\\Device\\Harddisk0\\Partition1");
    ObCreateSymbolicLink(&link, &device);   // fails harmlessly if it is already there

    WIN32_FIND_DATAA found;
    HANDLE find = FindFirstFileA("PrsmG:\\Games\\*", &found);
    if (find == INVALID_HANDLE_VALUE) return;
    do
    {
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && strlen(found.cFileName) < 43)
            AddGame(found.cFileName);
    }
    while (s_table->count < MAXGAMES && FindNextFileA(find, &found));
    FindClose(find);
}

// The content record the dash would hold for an installed game. The file name marks it as ours.
static void Record(BYTE* rec, DWORD index)
{
    const Game& g = s_table->game[index];
    memset(rec, 0, 512);
    *(DWORD*)rec = 1;                                  // hard drive
    *(DWORD*)(rec + 4) = g.xbe ? 0x5000 : 0x4000;      // Xbox original or installed 360 game
    memcpy(rec + 8, g.name, sizeof(g.name));
    memcpy(rec + 264, "PRSM", 4);
    rec[268] = "0123456789ABCDEF"[index >> 4];
    rec[269] = "0123456789ABCDEF"[index & 15];
    *(DWORD*)(rec + 320) = g.title;
}

static const Game* Ours(const BYTE* rec)
{
    if (!s_table || memcmp(rec + 264, "PRSM", 4)) return NULL;
    DWORD index = 0;
    for (int i = 268; i < 270; i++) index = index * 16 + (rec[i] <= '9' ? rec[i] - '0' : rec[i] - 'A' + 10);
    return index < s_table->count ? &s_table->game[index] : NULL;
}

void GamesReset()
{
    s_table = NULL;   // the previous dash's memory went with it
}

// Replaces the content worker's shared lock, which it takes every 5 seconds. A device rescan empties the
// list, so the games go back in whenever they are missing.
void GamesLockHook(BYTE* lock)
{
    BYTE* cache = lock - 100;
    if (!s_table) Scan();

    ExAcquireReadWriteLockShared(lock);
    if (!s_table || !s_table->count) return;
    BYTE rec[512];
    Record(rec, 0);
    if (FIND_CONTENT(cache + 24, rec) != -1) return;

    ExReleaseReadWriteLock(lock);
    ExAcquireReadWriteLockExclusive(lock);
    for (DWORD i = 0; i < s_table->count; i++)
    {
        Record(rec, i);
        ADD_CONTENT(cache, rec);
    }
    ExReleaseReadWriteLock(lock);
    ExAcquireReadWriteLockShared(lock);
}

DWORD GamesMetaDataHook(const BYTE* rec, BYTE* meta, void* overlapped)
{
    const Game* g = Ours(rec);
    if (!g) return GET_METADATA(rec, meta, overlapped);

    DWORD version = 2;
    memset(meta, 0, METASIZE);
    memcpy(meta, rec + 4, 4);
    memcpy(meta + 4, &version, 4);
    memcpy(meta + 0x1C, &g->title, 4);
    for (int i = 0; i < 18; i++) memcpy(meta + 0xCD + i * 0x80, g->name, sizeof(g->name));   // every language
    memcpy(meta + 0x134D, g->name, sizeof(g->name));
    if (g->thumbSize)
    {
        memcpy(meta + 0x13CE, &g->thumbSize, 4);
        memcpy(meta + 0x13D2, &g->thumbSize, 4);
        memcpy(meta + 0x13D6, g->thumb, g->thumbSize);
        memcpy(meta + 0x53D6, g->thumb, g->thumbSize);
    }
    return ERROR_SUCCESS;
}

DWORD GamesLaunchHook(const BYTE* rec, const char* image)
{
    const Game* g = Ours(rec);
    if (!g) return LAUNCH(rec, image);

    char path[128];
    GamePath(path, "PrsmG:\\", *g);
    XLaunchNewImage(path, 0);
    return ERROR_SUCCESS;
}

// The refresh thread empties the content lists and enumerates the devices again, then tells
// the screens. This replaces its last enumeration call, so the games are back before that.
void GamesRefreshHook(BYTE* cache)
{
    ((void (*)(BYTE*))0x92202350)(cache);
    if (!s_table) Scan();
    for (DWORD i = 0; s_table && i < s_table->count; i++)
    {
        BYTE rec[512];
        Record(rec, i);
        ADD_CONTENT(cache, rec);
    }
}

// The library drops an entry whose package has no attributes; a folder game has no package.
DWORD GamesAttributesHook(const BYTE* rec, BYTE* attributes, void* overlapped)
{
    if (!Ours(rec))
        return ((DWORD (*)(const BYTE*, BYTE*, void*))0x92741764)(rec, attributes, overlapped);
    memset(attributes, 0, 36);
    return ERROR_SUCCESS;
}
