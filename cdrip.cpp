// "Rip CD" of the 9199 dash with cdrip.xex: WAV, FLAC or Opus into HDD:\\Music, with names from the net.
// Only this stays in memory: the hook where it begins. The pages are in ripcd.xex (ripcd.cpp), which goes into the
// dash's memory when Rip CD is chosen for the first time and is gone with the dash. It loads cdrip.xex, for as long as its pages are open.
// Without one of the two everything is stock.
#include "plugin.h"
#include "music.h"                          // XamPut, MusicScanLink
#include "ripcd.h"

bool CdNames(const Names*);                 // cdinfo.cpp
bool CdNamesPending();
void CdInfoDash();

extern "C" {
    LONG XexLoadImage(const char* name, DWORD flags, DWORD version, HANDLE* module);
    LONG XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
    LONG XexUnloadImage(HANDLE module);
    void* __cdecl malloc(size_t);           // codec/compat.cpp
    void __cdecl free(void*);
}
#define MODULE        "\\Device\\Harddisk0\\Partition1\\NXEfix\\ripcd.xex"

// ---- ripcd.xex ----
static const RipPages* g_pages;
static int WorkerThunk(DWORD* w, BYTE* disc) { return g_pages->Worker(w, disc); }
static int ProgressThunk(DWORD* s) { return g_pages->Progress(s); }
static int DropThunk(DWORD* w) { return g_pages->Drop(w); }
static const RipHost kHost = { RIPCD_VERSION, malloc, free, CdNames, CdNamesPending, XamPut, LibraryScan, MusicScanLink, LogNotify,
    { (DWORD)WorkerThunk, (DWORD)ProgressThunk, (DWORD)DropThunk } };
static bool Load()                          // on the dash's UI thread
{
    HANDLE module = NULL;
    RipPagesFn get = NULL;
    LONG r = XexLoadImage(MODULE, 9, 0, &module);        // 9: a DLL (8) of the title (1). Without the 1 the kernel refuses it on a thread of the title: C0000022 (XexpAcquireLoaderLock)
    if (r >= 0 && (r = XexGetProcedureAddress(module, 1, (void**)&get)) >= 0 && get) g_pages = get(&kHost);
    if (r >= 0 && !g_pages) XexUnloadImage(module);
    LogNotify(0xEA000003, r, g_pages != NULL);
    return g_pages != NULL;
}
static int SelectHook(DWORD* s, DWORD* m)   // the page behind Rip CD, until the module is there: then this is the module's function
{
    return m[1] == 19 && Load() ? g_pages->Select(s, m) : StockSelect(s, m);        // 19: the page opens
}
void CdRipDash()                            // the dash has just been loaded: the memory of the last one is gone
{
    CdInfoDash();
    g_pages = NULL;
    if (*(const DWORD*)SELECT_AT != SELECT_WAS) { LogNotify(0xEA000002, SELECT_AT, 0); return; }
    XamPut(SELECT_AT, (DWORD)SelectHook);
}
