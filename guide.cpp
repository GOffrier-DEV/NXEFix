// The 9199 (NXE) Guide and system pages in place of 17559's.
// HDD:\NXEfix\guide.xex is hud.xex 9199 moved to a free address, with its scenes in 17559's format and without imports
// (see guide\README.md). It is in memory only while the Guide is open; its calls into xam and the kernel are connected here. xam
// keeps the stock hud.xex and one pointer to its message procedure; ours goes there and picks which Guide answers.
// The other pages (friends, sign in, keyboard, ..) are files of the same kind, one each, at the address they had in 9199.
// xam loads and unloads one program at a time for them; for those in guide_pages.inl whose file is there it gets ours.
// Without the files, or when anything about one fails, 17559's own opens.
#include "plugin.h"
#include "music.h"
#include <string.h>

extern "C" {
    BOOL MmIsAddressValid(void*);
    LONG XexLoadImage(const char* name, DWORD flags, DWORD version, HANDLE* module);
    LONG XexGetModuleHandle(const char* name, HANDLE* module);
    LONG XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
    LONG XexUnloadImage(HANDLE module);
    LONG MmQueryStatistics(DWORD* statistics);
    LONG XexGetModuleSection(HANDLE module, const char* name, void** data, DWORD* size);
    int KeGetCurrentProcessType();
    LONG KeSetPriorityClassThread(void*, BOOL);
    LONG KeSetBasePriorityThread(void*, LONG);
}

#define FOLDER      "\\Device\\Harddisk0\\Partition1\\NXEfix\\"
#define BASE        0x91A00000              // guide.xex
#define STOCK_PROC  0x81AA0B58              // xam: hud.xex's procedure, its module handle behind it
#define STOCK_VALUE 0x913E5930
struct Imports { DWORD count, entry, base; };                       // the section "imports", then the list:
struct Import { DWORD at; BYTE slot, kernel; WORD ordinal; };       // slot 0: an address, 1: a call stub of four words

typedef int (*Proc)(DWORD message, DWORD* a, DWORD b);
static Proc g_stock, g_nxe;
static HANDLE volatile g_module;            // guide.xex, while the Guide is open
static HANDLE g_toastModule;                // toast.xex: 9199's pop-ups and message box icons, always there
static volatile bool g_ready;
#include "pages/files.inl"

// ---- threads that are in 9199 code: the Guide's and the ones that load pages and build tabs ----
static volatile LONG g_inside[4];
static LONG* Enter()                        // NULL: it already is in
{
    LONG me = (LONG)GetCurrentThreadId();
    for (int i = 0; i < 4; i++) if (g_inside[i] == me) return NULL;
    for (int i = 0; i < 4; i++) if (!InterlockedCompareExchange(&g_inside[i], me, 0)) return (LONG*)&g_inside[i];
    return NULL;
}
static void Leave(LONG* slot) { if (slot) InterlockedExchange(slot, 0); }
static bool Inside()
{
    LONG me = (LONG)GetCurrentThreadId();
    return g_inside[0] == me || g_inside[1] == me || g_inside[2] == me || g_inside[3] == me;
}
static void Alone()                         // a broadcast may still be in a module that is about to go (one second at most)
{
    LONG me = (LONG)GetCurrentThreadId();
    __sync();                               // whoever comes in now sees that it is going
    for (int n = 0, i = 0; n < 200 && i < 4; n++) {
        for (i = 0; i < 4 && (!g_inside[i] || g_inside[i] == me); i++);
        if (i < 4) Sleep(5);
    }
}

// ---- skin.xex: 9199's visuals, frame, sounds and shared texts, in memory only while something of 9199's is open ----
static HANDLE g_skinModule;
static volatile LONG g_skinLock;
static bool g_skinWanted, g_skinTask;       // these and the next two are for the holder of the lock
static DWORD g_skinClosed, g_skinLanguage;
static HANDLE SkinModule() { return g_skinModule; }
static bool Task(void (*function)(void*))
{
    DWORD attributes[2] = { 0x04000000, 0 };
    HANDLE task = NULL;
    LONG r = ((LONG (*)(void (*)(void*), void*, const DWORD*, HANDLE*))0x816BA440)(function, NULL, attributes, &task);
    if (r < 0) LogNotify(0xE9000000, r, 0);
    else if (task) ((void (*)(HANDLE))0x816B7B80)(task);
    return r >= 0;
}
static void SkinLock() { while (InterlockedCompareExchange(&g_skinLock, 1, 0)) Sleep(5); }
#include "pages/memory.inl"
static void SkinUnlock() { InterlockedExchange(&g_skinLock, 0); }
static void SkinDrop()
{
    LONG r = XexUnloadImage(g_skinModule);
    LogNotify(0xE9000018, r, 0);
    g_skinModule = NULL;
}
static volatile bool g_warm;                // the dash is up: the skin and the Guide's program stay, see GuideTick
static void SkinGone(void*)                 // three seconds after the last closing: the closing sound is from it. In a dash without room for GuideTick 30
{
    for (;;) {
        SkinLock();
        if (g_skinWanted || g_warm || GetTickCount() - g_skinClosed >= (DashRunning() ? 30000u : 3000u)) break;
        SkinUnlock();
        Sleep(250);
    }
    if (!g_skinWanted && !g_warm && g_skinModule) SkinDrop();
    g_skinTask = false;
    SkinUnlock();
    Memory(0xE9000017);
}
static bool SkinFile(bool wanted)
{
    SkinLock();
    if (!wanted) {
        if (g_skinWanted) {
            g_skinWanted = false;
            g_skinClosed = GetTickCount();
            if (!g_skinTask && !g_warm) g_skinTask = Task(SkinGone);        // one of them at a time
        }
    } else {
        if (g_skinModule && !g_skinWanted && g_skinLanguage != Language()) SkinDrop();
        g_skinWanted = true;
        if (!g_skinModule) {
            HANDLE module = NULL;
            LONG r = LoadOwn("skin", &module);
            if (r >= 0) { g_skinModule = module; g_skinLanguage = Language(); }
            LogNotify(0xE9000018, r, 1);    // from E9000016 to here: the file; from here to E9000008: its visuals
        }
    }
    SkinUnlock();
    return !wanted || g_skinModule != NULL;
}

#define SCENES 48                           // Friends: 5 and two more for each friend of a friend (90115DB0, 9012A728), all of them stay
static HANDLE g_scenes[SCENES];             // the latest ones it made
static DWORD g_nextScene;
static void Remember(HANDLE scene)          // in the place of one that is gone, so the main page isn't pushed out
{
    int i = 0;
    while (i < SCENES && g_scenes[i] && ((HANDLE (*)(HANDLE))0x817AF168)(g_scenes[i])) i++;    // XuiGetOuter: NULL for dead handles
    g_scenes[i < SCENES ? i : 1 + g_nextScene++ % (SCENES - 1)] = scene;      // and never the first: it is the one that stays longest
}
static WCHAR g_ours[2][32];                 // "section://<module>,", what the locators of its files begin with: the Guide, the open page
static void Locator(HANDLE module, WCHAR* to)
{
    WCHAR file[64];
    ((int (*)(HANDLE, const WCHAR*, const WCHAR*, WCHAR*, DWORD))0x816C8A48)(module, L"", L"", file, 64);
    const WCHAR* end = wcschr(file, ',');
    int length = end && end - file < 31 ? end + 1 - file : 0;
    wcsncpy(to, file, length);
    to[length] = 0;
}
static bool Ours(const WCHAR* name)
{
    for (int i = 0; name && i < 2; i++) if (g_ours[i][0] && !wcsncmp(name, g_ours[i], wcslen(g_ours[i]))) return true;
    return false;
}
static bool g_makeFrame;
static bool ToastScene(const WCHAR* base, const WCHAR* file, void* init, HANDLE* scene, int* result);      // pages/xamdrawn.inl
#include "pages/card.inl"
static int SceneCreate(const WCHAR* base, const WCHAR* file, void* init, HANDLE* scene)     // for all of xam
{
    int toast;
    if (ToastScene(base, file, init, scene, &toast)) return toast;
    WCHAR frame[64];
    if (g_makeFrame && file && wcsstr(file, L"hudbkgnd.xur")) {
        ((int (*)(HANDLE, const WCHAR*, const WCHAR*, WCHAR*, DWORD))0x816C8A48)(SkinModule(), L"skin", L"hudbkgnd.xur", frame, 64);
        LONG* slot = Enter();
        int r = ((int (*)(const WCHAR*, const WCHAR*, void*, DWORD, DWORD, HANDLE*))0x817C47D8)(base, frame, init, 0, 0, scene);
        Leave(slot);
        return r;                           // not one of the Guide's scenes: 17559's pages sit in it too
    }
    WCHAR card[64];
    if (file && Inside() && CardFile(file, card)) file = card;
    bool ours = Ours(base) || Ours(file);
    LONG* slot = ours ? Enter() : NULL;
    int r = ((int (*)(const WCHAR*, const WCHAR*, void*, DWORD, DWORD, HANDLE*))0x817C47D8)(base, file, init, 0, 0, scene);
    Leave(slot);
    if (!ours) return r;
    // No name is normal: after a button opened its page, XuiScene still tries the button's empty PressPath
    if (r >= 0) Remember(*scene);
    else if (file) LogNotify(0xE900000A, r, *(const DWORD*)file);       // and the first two letters of its name
    return r;
}
// ---- calls that changed or are gone ----
static int RegisterClass_(const DWORD* old, void** out)     // XUIClass got two more members
{
    DWORD c[10];
    memcpy(c, old, 12);
    c[3] = 0;                               // class details
    memcpy(c + 4, old + 3, 20);
    c[9] = 0;                               // extension class
    return ((int (*)(const DWORD*, void**))0x817B8A58)(c, out);
}
static int RegisterSysApp(HANDLE, DWORD, Proc proc, DWORD) { g_nxe = proc; return 0; }
static int UnregisterSysApp(HANDLE, DWORD, Proc) { return 0; }
// xam looks "hud" up by name and finds its own Guide's menus: take the module's
static int DynamicLocator(DWORD, HANDLE module, const WCHAR* section, const WCHAR* file, WCHAR* to, DWORD room)
{
    return ((int (*)(HANDLE, const WCHAR*, const WCHAR*, WCHAR*, DWORD))0x816C8A48)(module, section, file, to, room);
}
static int LoadTexts(const WCHAR* file, void** table)       // the shared texts are looked up by number, and those moved
{
    WCHAR own[128];
    if (!wcsncmp(file, L"sharedres://", 12)) { DynamicLocator(0, SkinModule(), L"skin", file + 12, own, 128); file = own; }
    return ((int (*)(const WCHAR*, void**))0x817C18E0)(file, table);
}
// The Games tab asks the marketplace for add-ons of the last game. No answer comes any more and the Guide can't close
// without one. This is 9199's own switch for it.
static int LiveSetting(const WCHAR* name, WCHAR* value, DWORD room, DWORD a, void* b, DWORD c)
{
    if (!wcscmp(name, L"GuideLastGamePlayedMarketplaceQueryEnabled")) { wcscpy(value, L"0"); return 0; }
    return ((int (*)(const WCHAR*, WCHAR*, DWORD, DWORD, void*, DWORD))0x8169AED8)(name, value, room, a, b, c);
}
// ---- requests ----
#include "pages/messenger.inl"
static int StartRequest(DWORD app, DWORD message, DWORD* overlapped, void* data, DWORD size)
{
    if (MsgOurs(app, message)) return MessengerStart(message, overlapped, data);
    if (app == 0xFC && message == 0x5804C) {        // FindGameOffers: 17559 refuses it and never completes it
        if (overlapped) { overlapped[0] = 1627; overlapped[1] = 0; overlapped[6] = 0x80004001; }
        return (int)0x80004001;
    }
    return ((int (*)(DWORD, DWORD, DWORD*, void*, DWORD))0x816A2F80)(app, message, overlapped, data, size);
}
static int InProcessCall(DWORD app, DWORD message, DWORD* data, DWORD size)
{
    int r = MessengerCall(app, message, data, (void*)size);
    // how the logon to Xbox LIVE went: 17559's programs take any success but "disconnected" for connected, 9199's this one alone
    return app == 0xFC && message == 0x58003 && r >= 0 && r != 0x001510F1 ? 0x001510F0 : r;
}
// 9199 passes the user first, 17559 doesn't have that argument
static int FormatTime(DWORD, ULONGLONG time, WCHAR* to, DWORD room) { return ((int (*)(ULONGLONG, WCHAR*, DWORD))0x816BF0E8)(time, to, room); }
static int FormatDate(DWORD, ULONGLONG time, WCHAR* to, DWORD room) { return ((int (*)(ULONGLONG, WCHAR*, DWORD))0x816BED50)(time, to, room); }
static int Zero() { return 0; }
static int NotFound() { return 1168; }                      // reminders
static int Failed() { return (int)0x80004005; }             // store departments
// There are none any more. After an error the store picker waits for ever (913FAEF8). So: answered, and nothing to read (1901): then both
// tabs end their wait animation and show the text 9199 has for an empty list, "Game departments appear here." (913FB9F0, 913FB970)
static int DepartmentList(DWORD, void**, void*, DWORD* overlapped)
{
    if (overlapped) overlapped[0] = overlapped[1] = overlapped[6] = 0;
    return 0;
}
static int ShowMessenger(DWORD user, DWORD) { return ((int (*)(DWORD))0x816C2210)(user); }                                  // quick chat
// 9199 (819169C0): message 21021h, hud.xex with {user, 7, tab}. 17559 opens hud.xex with a word in front for 21014h (816C77C8)
static int ShowStore(DWORD user, DWORD tab)                 // the store picker: 0 games, 1 videos
{
    DWORD p[4] = { 0, user, 7, tab };
    if (!((BOOL (*)(int))0x816CAC60)(2)) return 5;
    int r = ((int (*)(DWORD, DWORD, void*, DWORD))0x816A2FF8)(0xFE, 0x21014, p, sizeof(p));
    return ((int (*)(int, int))0x816C16C8)(r, 0);
}

struct Shim { WORD ordinal; void* to; };
static LONG LaunchTitle(const char* path, const char* mount, const char* arguments, DWORD flags);       // pages/games.inl
#include "pages/host.inl"
#define COUNT(table) (sizeof(table) / sizeof(table[0]))
static const Shim kOurs[] = {                               // for every module
    { 842, (void*)RegisterClass_ }, { 798, (void*)DynamicLocator }, { 834, (void*)LoadTexts },
    { 974, (void*)OldLocale }, { 978, (void*)OldLanguage },
    { 487, (void*)FormatTime }, { 488, (void*)FormatDate }, { 500, (void*)InProcessCall }, { 503, (void*)StartRequest }, { 863, (void*)SendMessage28 },
    { 421, (void*)LaunchTitle }, { 550, (void*)Zero }, { 766, (void*)ShowMessenger }, { 957, (void*)ShowStore },
    { 1400, (void*)NotFound }, { 1403, (void*)NotFound }, { 1404, (void*)NotFound },
    { 1801, (void*)LiveSetting }, { 1900, (void*)DepartmentList }, { 1901, (void*)Failed },
};
// Signing out waits in xam's queue behind a logon that is still running, 25 s after power-on. The Guide button closes the "Signing out" box and
// cancels the request: xam then clears the profile at once and the logon signs it in again. So the sign-out itself goes in without a way
// to cancel it, and the box waits for a second task behind it (as 544 XamUserFlushLogonQueue makes it); a cancelled task runs at once.
static void* g_outTask;
static XOVERLAPPED* g_out;
static int GuideLogon(const ULONGLONG* xuids, DWORD flags, XOVERLAPPED* overlapped)         // 523
{
    int (*logon)(const ULONGLONG*, DWORD, void*) = (int (*)(const ULONGLONG*, DWORD, void*))0x816D7D38;
    if (flags != 0x28 || !overlapped) return logon(xuids, flags, overlapped);
    if (g_outTask) ((void (*)(void*))0x816B7B80)(g_outTask);        // XamTaskCloseHandle
    g_outTask = NULL;
    g_out = NULL;
    int r = logon(xuids, flags | 0x40, NULL);                       // 40: doesn't wait
    if (r < 0) return r;
    memset(overlapped, 0, 12);
    overlapped->dwExtendedError = 0;
    overlapped->InternalLow = ERROR_IO_PENDING;
    const DWORD queue[2] = { 0x10000000, *(const DWORD*)0x81AA3E90 };
    r = ((int (*)(DWORD, void*, const DWORD*, void**))0x816BA440)(0x816D9178, overlapped, queue, &g_outTask);       // XamTaskSchedule
    if (r < 0) { g_outTask = NULL; overlapped->InternalLow = 0; return 0; }      // it is on its way all the same
    g_out = overlapped;
    return 0;
}
static int GuideCancel(XOVERLAPPED* overlapped, BOOL wait)          // 504
{
    if (overlapped == g_out && g_outTask && overlapped->InternalLow == ERROR_IO_PENDING) ((void (*)(void*))0x816BA658)(g_outTask);     // XamTaskCancel
    return ((int (*)(void*, BOOL))0x816A26F8)(overlapped, wait);
}
static const Shim kGuide[] = {
    { 587, (void*)RegisterSysApp }, { 588, (void*)UnregisterSysApp }, { 523, (void*)GuideLogon }, { 504, (void*)GuideCancel },
};
static int PageRegister(HANDLE, DWORD, Proc, DWORD);
static const Shim kPage[] = { { 587, (void*)PageRegister } };           // 588: xam's

static void* Lookup(const Shim* table, int count, WORD ordinal)
{
    for (int i = 0; i < count; i++) if (table[i].ordinal == ordinal) return table[i].to;
    return NULL;
}
static const Imports* Head(HANDLE module)
{
    void* p = NULL;
    DWORD size = 0;
    if (XexGetModuleSection(module, "imports", &p, &size) < 0 || !p || size < sizeof(Imports)) return NULL;
    const Imports* head = (const Imports*)p;
    return head->count <= (size - sizeof(Imports)) / sizeof(Import) && head->base < (DWORD)p && head->entry > head->base &&
        head->entry < (DWORD)p && MmIsAddressValid((void*)head->entry) ? head : NULL;
}
static int Connect(HANDLE module, const Shim* own, int count, bool page)        // how many couldn't be; its own table wins
{
    const Imports* head = Head(module);
    HANDLE xam = NULL, kernel = NULL;
    if (!head) return -1;
    if (XexGetModuleHandle("xam.xex", &xam) < 0 || XexGetModuleHandle("xboxkrnl.exe", &kernel) < 0) return -2;
    const Import* list = (const Import*)(head + 1);
    int missing = 0;
    for (DWORD i = 0; i < head->count; i++) {
        const Import& m = list[i];
        void* to = m.kernel ? Lookup(own, count, (WORD)(m.ordinal | 0x8000)) : NULL;
        if (m.at < head->base || m.at >= (DWORD)head) return -3;
        if (!m.kernel && !(to = Lookup(own, count, m.ordinal)) &&
            !(to = page ? Lookup(kPage, COUNT(kPage), m.ordinal) : Lookup(kGuide, COUNT(kGuide), m.ordinal)))
            to = Lookup(kOurs, COUNT(kOurs), m.ordinal);
        if (!to && (XexGetProcedureAddress(m.kernel ? kernel : xam, m.ordinal, &to) < 0 || !to)) {
            LogNotify(0xE9000001, (m.kernel << 16) | m.ordinal, m.at);
            missing++;
            continue;
        }
        if (!m.slot) { XamPut(m.at, (DWORD)to); continue; }
        XamJump(m.at, to);
    }
    return missing;
}
static int Main(HANDLE module, DWORD reason)                // its DllMain
{
    const Imports* head = Head(module);
    return head ? ((int (*)(HANDLE, DWORD, DWORD))head->entry)(module, reason, 0) : 0;
}

// ---- time to work ----
// While a title runs, the system's threads of the low class get a moment of each frame and no more: a loop of one millisecond took the Guide's
// thread one or two frames, on any processor, and opening the Guide a second longer. xam has the higher class for work that can't wait (816963E0).
// In the dash the two stretches of real work get it, some 50 ms, on processor 5, away from the dash's drawing. Never while xam waits in a loop: a
// thread it waits for can be on the same processor and would never run. In a game all is as xam has it: the time would be the game's
class Fast {
    void* thread;
    DWORD was;
public:
    Fast() : thread(NULL)
    {
        if (!DashRunning()) return;
        void* me;
        __asm { lwz r11, 0x100(r13) }
        __asm { stw r11, me }
        if (*((const BYTE*)me + 0xC9) == 13) return;        // it has it, as xam looks (816963E0)
        thread = me;
        was = GetCurrentProcessorNumber();
        XSetThreadProcessor(GetCurrentThread(), 5);
        KeSetPriorityClassThread(thread, TRUE);
    }
    ~Fast()
    {
        if (!thread) return;
        KeSetPriorityClassThread(thread, FALSE);
        KeSetBasePriorityThread(thread, 1);                 // as xam's threads have it (816B92C8)
        XSetThreadProcessor(GetCurrentThread(), was);
    }
};

// ---- its skin ----
// xam's XUI looks a visual up as prefix + name first and as plain name after. The prefix is asked from the scene around
// the control, which 9199's can't answer: it is ours while the 9199 Guide is running and below the scenes it made
// (its tabs are filled from timers). The same for the other pages.
static const WCHAR kPrefix[] = L"nxe_";
static bool g_skin;
#define HUD_OBJECT 0x81AA2160               // xam's Guide host; its frame scene's object
#define HUD_FRAME 0x81A9DE68

static HANDLE g_panel;                      // the panel in 9199's frame (its picture asks too)
static bool Below(HANDLE object)
{
    // A message box: xam makes it on its own time and puts it right into the frame (817CE9F0)
    void* box = ((void* (*)(const WCHAR*))0x817B3770)(L"XuiMessageBox");
    for (int depth = 0; object && depth < 32; depth++) {
        if (object == g_panel || (box && ((BOOL (*)(HANDLE, void*))0x817AEF70)(object, box))) return true;
        for (int i = 0; i < SCENES; i++) if (g_scenes[i] == object) return true;
        HANDLE parent = NULL;
        if (((int (*)(HANDLE, HANDLE*))0x817BCC38)(object, &parent) < 0) break;
        object = parent;
    }
    return false;
}

static bool OfToast(HANDLE object);         // pages/xamdrawn.inl
static const WCHAR* PrefixHook(HANDLE object)
{
    if (OfToast(object)) return L"nxt_";
    if (g_skin && (Inside() || Below(object))) return kPrefix;
    DWORD message[16];                      // as xam does it
    const WCHAR* prefix;
    ((void (*)(void*, const WCHAR**))0x817E16F8)(message, &prefix);
    HANDLE outer = ((HANDLE (*)(HANDLE))0x817AF168)(object);
    return ((int (*)(HANDLE, void*))0x817B3D98)(outer, message) < 0 ? NULL : prefix;
}

static bool Skin(bool load)                 // in memory only while a 9199 page is open. False: no room for all of it
{
    static bool whole;
    if (g_skin == load) return !load || whole;
    if (load) {
        WCHAR file[64];
        DynamicLocator(0, SkinModule(), L"skin", L"skin.xur", file, 64);
        int r = ((int (*)(const WCHAR*, const WCHAR*))0x817C62C0)(file, kPrefix);
        LogNotify(0xE9000008, r, GetCurrentThreadId());
        g_skin = true;                      // also after a failure: part of it may be there
        whole = r >= 0;                     // the visuals behind the one that failed are missing (817C62C0)
    } else {
        ((void (*)(const WCHAR*))0x817C6170)(kPrefix);
        g_skin = false;
        memset(g_scenes, 0, sizeof(g_scenes));
    }
    return !load || whole;
}

// 9199's typeface. 9199 (81919AF8) takes XenonJKLatin for every language but Traditional Chinese. The latin, greek and cyrillic letters
// are the same in both files; XenonCLatin has no Japanese, no Korean and fewer signs, but its index is 114 KB smaller (in xam's
// XUI heap, while something is open). So the big one is used where it is: with its two files in HDD:\NXEfix.
static bool g_jk;
static void Font(bool ours)
{
    static DWORD known;                     // the language it was registered for
    static bool used;
    if (ours == used) return;
    if (ours) {                             // a font is made each time to see that the file can be read: without one there is no text
        MusicScanLink();                    // the title that was running then may be gone, and its drives with it
        HANDLE font = NULL;
        int r = 0;
        DWORD language = Language();
        if (known != language) {            // xam replaces one of the same name
            bool jk = language == 2 || language == 7 || (g_jk && language != 8 && ((DWORD (*)())0x816FB270)() != 0x102);   // China: XenonSCLatin
            struct { const WCHAR* name; const WCHAR* file; const WCHAR* patch; DWORD adjust; const WCHAR* fallback; } face = { L"nxe",
                jk ? L"file://PrsmM:/NXEfix/XenonJKLatin.xtt" : L"file://PrsmM:/NXEfix/XenonCLatin.xtt",
                jk ? L"file://PrsmM:/NXEfix/XenonJKLatin.xttp1" : L"file://PrsmM:/NXEfix/XenonCLatin.xttp1", 0, NULL };
            r = ((int (*)(void*, BOOL))0x817DEA18)(&face, FALSE);
            known = r >= 0 ? language : 0;
        }
        if (r >= 0) r = ((int (*)(const WCHAR*, float, DWORD, DWORD, HANDLE*))0x81792D88)(L"nxe", 10.0f, 0, 0, &font);
        LogNotify(0xE900000C, r, (DWORD)font);
        if (r < 0 || !font) return;
        ((void (*)(HANDLE))0x81792520)(font);
    }
    RtlEnterCriticalSection((RTL_CRITICAL_SECTION*)0x81ACA584);
    ((int (*)(WCHAR**, const WCHAR*))0x817ACA98)((WCHAR**)0x81ACA5A0, ours ? L"nxe" : L"SegoeUI");
    RtlLeaveCriticalSection((RTL_CRITICAL_SECTION*)0x81ACA584);
    ((int (*)(HANDLE, DWORD))0x817C0EE0)(*(HANDLE*)(*(BYTE**)HUD_FRAME + 8), 4);    // texts make their font again when they are drawn
    used = ours;
}

// ---- xam's frame ----
// The panel, button legend, clock, gamer picture and sounds around every system page are one scene of xam's own. xam makes
// it at its start and keeps it. For the 9199 pages it makes it again from 9199's file (with the Kinect part and two elements
// its code can't do without), and from its own when they close or a 17559 page is opened from one. No page sits in it then.
static bool g_framed;                       // the scene is 9199's
static bool Reframe(bool ours)
{
    if (g_framed == ours) return true;
    BYTE* hud = *(BYTE**)HUD_OBJECT;
    BYTE* old = *(BYTE**)HUD_FRAME;
    if (!hud || !old) return false;
    HANDLE scene = *(HANDLE*)(old + 8);
    g_makeFrame = ours;
    int r = ((int (*)(void*))0x816929B8)(hud);
    g_makeFrame = false;
    LogNotify(0xE9000009, r, ours);
    BYTE* made = *(BYTE**)HUD_FRAME;
    if (r < 0 || made == old) { *(BYTE**)HUD_FRAME = old; return false; }
    *(DWORD*)(made + 0x68) = *(DWORD*)(old + 0x68);         // XamOverrideHudOpenType
    *(DWORD*)(made + 0x6C) = *(DWORD*)(old + 0x6C);
    ((int (*)(void*, DWORD))0x81692C60)(made, *(DWORD*)(old + 0x60));       // whose Guide it is, and the picture
    ((int (*)(HANDLE))0x817B40D0)(scene);
    g_framed = ours;
    g_panel = NULL;
    if (ours && ((int (*)(HANDLE, const WCHAR*, HANDLE*))0x817BD708)(*(HANDLE*)(made + 8), L"Blade_Center", &g_panel) >= 0)
        ((int (*)(HANDLE))0x817C0008)(g_panel);             // takes its visual again, 9199's now
    return true;
}
static int Call(Proc proc, DWORD message, DWORD* a, DWORD b)
{
    LONG* slot = Enter();
    int r = proc(message, a, b);
    Leave(slot);
    return r;
}

// ---- which one answers ----
// xam opens an application like this (xam 17559, 816CE108 on the Guide's thread and 816CD988 on a loader thread): opening
// animation, load the program, 80000004 there, 8000000C there, then on the Guide's thread 8000000B, 80000008 and 8000000A
// once per frame. When another one is opened on top: 80000009 (save), 80000003, 80000005, unload, and later all of it again
// with what was saved. Closing: 80000003, 80000005, unload, closing animation. Only one is loaded at any time. Everything
// else is a broadcast and comes on any thread: no XUI calls for those.
struct Page {
    const char* stock;                      // 17559's program
    const char* file;                       // 9199's, in HDD:\NXEfix
    const DWORD* (*open)(const DWORD* p, DWORD* room);      // 17559's open parameters (or NULL) as 9199 wants them. Refused: No
    const Shim* shims;                      // calls that only this one needs changed: SHIMS(table) or NONE
    int count;
};
#define ROOM 412                            // words, zero before each call (friends has 1616 bytes)
static const DWORD kNo = 0;
#define No (&kNo)
#define SHIMS(table) table, COUNT(table)
#define NONE NULL, 0
#include "guide_pages.inl"                  // kPages: the Guide first
#define PAGES (sizeof(kPages) / sizeof(kPages[0]))

static bool g_there[PAGES];                 // has a file
static BYTE g_failed[PAGES];                // twice: 17559's until the next power-on
static const Page* g_now;                   // the application that is being opened or is open: ours, or NULL
static DWORD g_homeSince;                   // GuideDashPath: the home page is up
#include "pages/games.inl"
static volatile bool g_opening;             // a program is being opened: until it has shown its first page

// xam's object for an application: +08 module, +0C procedure, +18 what was saved, +20 name (32 bytes), +48 flags.
// The end of the name's room says which 9199 page it is, so that it gets back what it saved itself.
static void SetMark(BYTE* app, const Page* page)
{
    if (strlen((const char*)app + 0x20) >= 0x1C) return;                // no page of ours has such a long name
    app[0x3C] = 0;
    app[0x3D] = page ? (BYTE)(page - kPages + 1) : 0;
    app[0x3E] = (BYTE)~app[0x3D];
}
static const Page* Marked(const BYTE* app)
{
    if (strlen((const char*)app + 0x20) >= 0x1C || app[0x3C] || app[0x3E] != (BYTE)~app[0x3D]) return NULL;
    return app[0x3D] && app[0x3D] <= PAGES ? &kPages[app[0x3D] - 1] : NULL;
}
static const Page* Find(const BYTE* app, const DWORD* p)
{
    if (!g_ready || !Allowed()) return NULL;
    for (int i = 0; i < PAGES; i++) {
        DWORD room[ROOM] = { 0 };
        if (g_there[i] && g_failed[i] < 2 && !strcmp((const char*)app + 0x20, kPages[i].stock) && kPages[i].open(p, room) != No)
            return Enough(&kPages[i]) ? &kPages[i] : NULL;
    }
    return NULL;
}
static void Failed_(const Page* page) { BYTE& f = g_failed[page - kPages]; if (f < 2) f++; }

#include "pages/xamdrawn.inl"

// ---- the program is read while the look is made and xam plays its opening animation; xam itself only starts behind that ----
static const Page* volatile g_earlyPage;
static DWORD g_earlyLanguage;
static HANDLE volatile g_early;
static volatile LONG g_earlyState;          // 0 nothing, 1 it is being read, 2 read, 3 somebody is taking it
static void EarlyRead(void*)
{
    HANDLE module = NULL;
    g_earlyLanguage = Language();
    if (LoadOwn(g_earlyPage->file, &module) >= 0) g_early = module;
    __lwsync();
    g_earlyState = 2;
}
static void EarlyDrop();
static void EarlyStart(const Page* page)    // on the Guide's thread
{
    if (page == &kPages[0] && g_module) return;
    if (g_earlyState && g_earlyPage != page) EarlyDrop();       // GuideTick's
    if (InterlockedCompareExchange(&g_earlyState, 1, 0)) return;
    g_earlyPage = page;
    if (!Task(EarlyRead)) g_earlyState = 0;
}
static HANDLE EarlyTake()
{
    for (LONG s; (s = g_earlyState) != 2 || InterlockedCompareExchange(&g_earlyState, 3, 2) != 2; Sleep(5)) if (!s) return NULL;
    __lwsync();
    HANDLE module = InterlockedExchangePointer((void* volatile*)&g_early, NULL);
    g_earlyState = 0;
    return module;
}
static void EarlyDrop()                     // nobody came for it: the opening failed before
{
    HANDLE module = EarlyTake();
    if (module) XexUnloadImage(module);
}
static LONG LoadPage(const Page* page, HANDLE* module)      // on the loader's thread
{
    HANDLE early = EarlyTake();             // its page is known once it is there
    if (early && g_earlyPage == page && g_earlyLanguage == Language()) { *module = early; return 0; }
    if (early) XexUnloadImage(early);
    return LoadOwn(page->file, module);
}

static bool Look(bool ours, const Page* page = NULL)        // on the Guide's thread only, while no page is in the frame. page: is opened next
{
    if (ours) {
        if (!g_framed) Memory(0xE9000016);
        if (SkinFile(true)) {
            if (page) EarlyStart(page);     // behind the skin: the kernel loads one file at a time
            if (Skin(true) && Reframe(true)) { Font(true); CardScore(true); Memory(0xE9000017); return true; }
        }
    }
    if (!Reframe(false)) return false;      // the frame is still made of the skin's files
    CardScore(false);
    Font(false);
    Skin(false);
    SkinFile(false);
    return !ours;
}

// xam: before the opening animation, and before every application that is loaded with or without one
static void OpeningHook(void* hud, DWORD user)
{
    BYTE* app = *(BYTE**)0x81AA20F4;
    Fast fast;
    g_opening = true;
    __sync();                               // Warm looks at it after it has said that it reads
    if (*(DWORD*)0x81AA2100) {              // back to one that was saved: only the one that saved it can read it
        g_now = app ? Marked(app) : NULL;
        if (!g_now) EarlyDrop();
        Look(g_now != NULL, g_now);
    } else {
        g_now = app ? Find(app, *(const DWORD**)0x81AA20F8) : NULL;
        if (!Look(g_now != NULL, g_now)) {
            g_now = NULL;
            EarlyDrop();                    // it is where 17559's has to go, most of them are at 90100000
        }
        if (app) SetMark(app, g_now);
    }
    ((void (*)(void*, DWORD))0x81693E08)(hud, user);        // the gamer picture: of the new frame
}
// xam: loaded, about to be shown. The look changes here only if ours didn't load (the loader is the wrong thread for it)
static int ShowingHook(void* app, DWORD message, DWORD* a, DWORD* b)
{
    Look(g_now != NULL);
    return ((int (*)(void*, DWORD, DWORD*, DWORD*))0x816A2B90)(app, message, a, b);
}
static void NothingOpen()
{
    bool ours = g_framed;
    EarlyDrop();
    Look(false);
    g_now = NULL;
    g_opening = false;
    if (ours) ((void (*)(BOOL))0x8177E228)(TRUE);           // 948: XUI keeps up to 768 KB of pictures nobody uses (816C8328)
}
// xam: after the closing animation
static void ClosedHook()
{
    NothingOpen();
    ((void (*)())0x816C9AB8)();
}
// xam 816CE6C4: a program didn't open, and whoever asked for it doesn't want it any more (r11 = 1): there is no error box then. With the
// panel up it closes that next (816CD6E8). Without one (friends and others open it themselves) nothing else follows
static void Cancelled() { if (!*(volatile DWORD*)0x81AA2188) NothingOpen(); }
static __declspec(naked) void CancelledHook()               // in place of cmplwi cr6, r11, 1. The way here (XamJump) has used up r11:
{                                                           // it is made again from what it came from, bit 0 of 81AA2124
    __asm {
        lwz r11, 0x44(r31)
        clrlwi r11, r11, 31
        cmplwi cr6, r11, 1
        bnelr cr6
        mflr r12
        stw r12, -8(r1)
        stwu r1, -0x60(r1)
        bl Cancelled
        addi r1, r1, 0x60
        lwz r12, -8(r1)
        mtlr r12
        li r11, 1
        cmplwi cr6, r11, 1
        blr
    }
}

// ---- the Guide ----
// In 9199 hud.xex was always in memory, but between 80000005 and the next 80000004 there is nothing in it that counts: its one object
// is made and deleted with these (913E6430), waits for its two tasks (913F7688, 913FDDA8), and its DllMain only registers the procedure.
static bool GuideLoad()                     // on the loader's thread
{
    if (g_module) return true;              // it refused to close
    HANDLE module = NULL;
    LONG r = LoadPage(&kPages[0], &module);
    LogNotify(0xE9000000, r, (DWORD)module);
    if (r < 0) return false;
    const Imports* head = Head(module);
    int missing = head && head->base == BASE ? Connect(module, kPages[0].shims, kPages[0].count, false) : -4, ok = 0;
    g_nxe = NULL;
    if (!missing) ok = Main(module, 1);
    if (ok && g_nxe) {
        Locator(module, g_ours[0]);
        g_module = module;
        return true;
    }
    LogNotify(0xE9000006, missing, ok);
    if (ok) Main(module, 0);
    XexUnloadImage(module);
    return false;
}
static void GuideGone()
{
    HANDLE module = g_module;
    if (!module || *(void**)(BASE + 0x23F70)) return;       // its object is still there: it didn't close
    g_module = NULL;
    g_ours[0][0] = 0;
    Alone();
    Main(module, 0);
    g_nxe = NULL;
    LogNotify(0xE9000007, XexUnloadImage(module), 0);
}
static int GuideProc(DWORD message, DWORD* a, DWORD b)
{
    static bool nxe;                        // the Guide that is open, or was last
    if (message == 0x80000004) {            // open: {1 new or 2 as it was, parameters or what was saved, module, user}
        bool fresh = (a[0] & 1) != 0;
        nxe = g_now == &kPages[0];
        if (nxe) {
            int r = (int)0x80004005;
            if (GuideLoad()) {
                DWORD room[ROOM] = { 0 };
                DWORD open[4] = { a[0], fresh ? (DWORD)g_now->open((const DWORD*)a[1], room) : a[1], (DWORD)g_module, a[3] };
                r = Call(g_nxe, message, open, b);
                LogNotify(0xE9000002, r, a[0]);
                if (r >= 0) MessageBoxResult(); else GuideGone();
            }
            if (r >= 0 || !fresh) return r;
            Failed_(g_now);
            g_now = NULL;                   // its look goes at ShowingHook
            nxe = false;
            SetMark(*(BYTE**)0x81AA20F4, NULL);
        }
        return g_stock(message, a, b);
    }
    if (!nxe) return g_stock(message, a, b);
    if (message == 0x80000008 && g_module) {
        LogNotify(0xE9000003, 0, 0);
        DWORD user = ((DWORD (*)())0x81692440)();           // 17559 asks again who has the Guide, 9199 doesn't
        BYTE* guide = *(BYTE**)(BASE + 0x23F70);
        if (guide && user < 4) *(DWORD*)(guide + 0x48) = user;
    }
    // Its application object is missing when a broadcast comes before the open: it would read through NULL.
    // 80000005 comes with xam's lock on the application, when no broadcast is in here (816BCF60)
    LONG* slot = Enter();                   // in first, then the look whether it still is there: Alone()
    __sync();
    int r = 0;
    if (g_module && *(void* volatile*)(BASE + 0x23F70)) {
        if (message == 0x80000008) { Fast fast; r = g_nxe(message, a, b); }       // the first page
        else r = g_nxe(message, a, b);
    }
    Leave(slot);
    if (message == 0x80000005) {
        memset(g_scenes, 0, sizeof(g_scenes));              // they are gone. The look stays: OpeningHook, ClosedHook
        GuideGone();
    }
    if (message == 0x80000008) g_opening = false;
    if (message == 0x80000008 || message == 0x80000005) {
        LogNotify(message == 0x80000008 ? 0xE9000004 : 0xE9000005, r, 0);
        if (r < 0 && message == 0x80000008) g_failed[0] = 2;                // the stock one from the next press on
        if (r >= 0 && message == 0x80000008) Memory(0xE9000050);
    }
    return r;
}

// ---- the other pages ----
static struct {
    BYTE* app;                              // xam's object it was loaded for
    HANDLE module;
    Proc proc;
    volatile bool open;
    DWORD* room;                            // its parameters: it may keep the address
} g_page;

static int PageProc(DWORD message, DWORD* a, DWORD b)
{
    Proc proc = g_page.proc;
    if (!proc) return (int)0x80004005;
    if (message == 0x80000004) {
        const Page* page = g_now;
        DWORD open[4] = { a[0], a[1], (DWORD)g_page.module, a[3] };
        if (page && (a[0] & 1)) {
            if (!g_page.room && ((int (*)(DWORD, DWORD, DWORD**))0x816E67A0)(0, ROOM * 4, &g_page.room) < 0) {     // XamAlloc
                g_page.room = NULL;
                return (int)0x8007000E;
            }
            memset(g_page.room, 0, ROOM * 4);
            open[1] = (DWORD)page->open((const DWORD*)a[1], g_page.room);
            if (open[1] == (DWORD)No) return (int)0x80004005;       // changed its mind since Find(): 17559's opens
        }
        g_page.open = true;                 // it may ask xam for things that answer with a message
        int r = Call(proc, message, open, b);
        if (r < 0) g_page.open = false;
        LogNotify(0xE9000012, r, a[0]);
        return r;
    }
    LONG* slot = Enter();                   // in first, then the look whether it still is there: PageGone()
    __sync();
    bool open = g_page.open;                // no: a broadcast before it was opened, as if it wasn't there yet
    int r = (int)0x80004005;
    if (open) {
        if (message == 0x80000008) { Fast fast; r = proc(message, a, b); }
        else r = proc(message, a, b);
    }
    Leave(slot);
    if (!open) return r;
    if (message == 0x80000005) {
        g_page.open = false;
        memset(g_scenes, 0, sizeof(g_scenes));
    }
    if (message == 0x80000008) {
        g_opening = false;
        LogNotify(0xE9000014, r, 0);
        Memory(0xE9000050);
        // 80004004: it already was about to close, not a failure. "Create profile" says so after B in the device selector (901065C8)
        if (g_now && r != (int)0x80004004) { if (r < 0) Failed_(g_now); else g_failed[g_now - kPages] = 0; }
    }
    return r;
}
static int PageRegister(HANDLE module, DWORD id, Proc proc, DWORD number)       // the numbers are the same in 17559
{
    g_page.proc = proc;
    return ((int (*)(HANDLE, DWORD, Proc, DWORD))0x816BC9D0)(module, id, PageProc, number);
}
static void PageGone(bool attached)         // before the module goes: its entry point is a stub, its own DllMain is ours to call
{
    HANDLE module = g_page.module;
    g_page.open = false;
    Alone();                                // it didn't open: xam unloads it without the lock that keeps broadcasts out (816BCF14)
    if (attached) Main(module, 0);
    if (g_page.room) ((void (*)(void*))0x816E6AB0)(g_page.room);            // XMemFree
    g_page.room = NULL;
    g_page.proc = NULL;
    g_page.module = NULL;
    g_page.app = NULL;
    g_ours[1][0] = 0;
}
static bool PageLoad(BYTE* app, const Page* page)           // on the loader's thread, a xam task: the module is the system's
{
    HANDLE module = NULL;
    LONG r = LoadPage(page, &module);
    LogNotify(0xE9000010, r, page - kPages);
    if (r < 0) return false;
    g_page.app = app;
    g_page.module = module;
    int missing = Connect(module, page->shims, page->count, true), ok = 0;
    if (!missing) {
        Locator(module, g_ours[1]);
        *(HANDLE*)(app + 8) = module;       // 588 compares it
        ok = Main(module, 1);
        if (ok && *(Proc*)(app + 12) == PageProc && g_page.proc) return true;
    }
    LogNotify(0xE9000011, missing, ok);
    PageGone(ok != 0);
    *(HANDLE*)(app + 8) = NULL;
    *(Proc*)(app + 12) = NULL;
    XexUnloadImage(module);
    return false;
}

// xam 816BCD08 loads an application: is it one that can be downloaded (817F5818), the program itself, 80000004.
static int SizeHook(const char* name, DWORD* size)          // the first question. No: it goes on to LoadHook
{
    BYTE* app = (BYTE*)name - 0x20;
    const Page* page = g_now;
    if (app == *(BYTE**)0x81AA20F4 && app == *(BYTE**)0x81AA0B98 && page && page != &kPages[0]) {
        if (PageLoad(app, page)) return (int)0x80004005;
        Failed_(page);
        if (!*(DWORD*)0x81AA2100) {         // what a 9199 page saved is nothing for 17559's: then it fails there
            g_now = NULL;
            SetMark(app, NULL);
        } else return (int)0x80004005;
    }
    return ((int (*)(const char*, DWORD*))0x817F5818)(name, size);
}
static LONG LoadHook(const char* name, DWORD flags, DWORD version, HANDLE* module)
{
    BYTE* app = (BYTE*)name - 0x20;
    if (app == *(BYTE**)0x81AA20F4 && app == *(BYTE**)0x81AA0B98 && g_now && g_now != &kPages[0]) {
        if (g_page.module && g_page.app == app) { *module = g_page.module; return 0; }
        return (LONG)0xC0000135;            // could not be loaded again
    }
    return XexLoadImage(name, flags, version, module);
}
static int OpenHook(BYTE* app, DWORD message, DWORD* a, DWORD* b)
{
    int (*send)(void*, DWORD, DWORD*, DWORD*) = (int (*)(void*, DWORD, DWORD*, DWORD*))0x816A2B90;
    int r = send(app, message, a, b);
    if (r >= 0 || !g_page.module || g_page.app != app || !(a[0] & 1)) return r;
    // 9199's page doesn't want to: 17559's instead, loaded the way xam does it
    HANDLE module = g_page.module;
    if (g_now) Failed_(g_now);
    g_now = NULL;
    SetMark(app, NULL);
    PageGone(true);
    *(Proc*)(app + 12) = NULL;
    *(HANDLE*)(app + 8) = NULL;
    XexUnloadImage(module);
    DWORD size;
    LONG l = ((int (*)(const char*, DWORD*))0x817F5818)((const char*)app + 0x20, &size) >= 0 ? ((LONG (*)(BYTE*))0x816BC5C0)(app)
        : XexLoadImage((const char*)app + 0x20, 0x40000008, ((DWORD (*)())0x816E0250)(), (HANDLE*)(app + 8));
    if (l < 0) return l | 0x10000000;
    a[2] = *(DWORD*)(app + 8);
    b[0] = 0;
    return send(app, message, a, b);
}
static LONG UnloadHook(HANDLE module)
{
    if (!module) return 0;                  // OpenHook found nothing to put in its place
    bool ours = module == g_page.module;
    if (ours) PageGone(true);
    LONG r = XexUnloadImage(module);
    if (ours) LogNotify(0xE9000015, r, MmIsAddressValid((void*)0x90100000));
    return r;
}

#include "pages/app.inl"
#include "pages/dashlink.inl"

// ---- installing ----
static const XamHook kHooks[] = {
    { 0x817E1CF0, 0x7D8802A6, (void*)PrefixHook }, { 0x817C4A58, 0x7CC83378, (void*)SceneCreate },
    { 0x816CE4A0, 0x4BFC5969, (void*)OpeningHook }, { 0x816CE3B4, 0x4BFFB705, (void*)ClosedHook },
    { 0x816CE5E8, 0x4BFD45A9, (void*)ShowingHook }, { 0x816A13FC, 0x4BFFF975, (void*)LaunchTitle },
    { 0x816C8F14, 0x4BFD7E5D, (void*)LaunchForCd },
    { 0x816AA664, 0x4803658D, (void*)ToastText }, { 0x816AA6A4, 0x4803654D, (void*)ToastText },
    { 0x816AA784, 0x4803646D, (void*)ToastText }, { 0x816923FC, 0x48036835, (void*)IconLocator },
    { 0x816BCD70, 0x48138AA9, (void*)SizeHook }, { 0x816BCDC8, 0x483B54ED, (void*)LoadHook },
    { 0x816BCED8, 0x4BFE5CB9, (void*)OpenHook },
    { 0x81693F78, 0x48129E71, (void*)FrameName }, { 0x81693F9C, 0x48129E4D, (void*)FrameName },
    { 0x816C1774, 0x4801B9A5, (void*)SigninGateHook }, { 0x816CD3F4, 0x4BFDDEB5, (void*)ToastStep },
    { 0x816CE6C4 | MAKE_CALL, 0x2B0B0001, (void*)CancelledHook },
    { 0x816F00E4, 0x4BFFFDEC, (void*)LaunchContent }, { 0x816F0104, 0x4BFFFDCC, (void*)LaunchContent },
    { 0x816BCF14, 0x483B5381, (void*)UnloadHook }, { 0x816BD010, 0x483B5285, (void*)UnloadHook },
};
#define HOOKS (sizeof(kHooks) / sizeof(kHooks[0]))
#define STUBS 0x81A7F400                    // behind music.cpp's
static void Load(void*)                     // a xam task: the modules belong to the system, not to the dash
{
    const DWORD* stock = (const DWORD*)STOCK_PROC;
    for (int i = 0; i < 100 && !(stock[0] && stock[1]); i++) Sleep(100);
    if (stock[0] != STOCK_VALUE || !stock[1]) { LogNotify(0xE9000000, 1, stock[0]); return; }
    HANDLE module = NULL;
    LONG r = LoadOwn("toast", &module);     // without it the pop-ups stay 17559's
    LogNotify(0xE9000021, r, (DWORD)module);
    if (r >= 0) g_toastModule = module;
    g_stock = (Proc)stock[0];
    if (!XamHooks(kHooks, HOOKS, STUBS)) { LogNotify(0xE9000006, 0, 1); return; }
    XamPut(STOCK_PROC, (DWORD)GuideProc);
    g_ready = true;
}

// ---- ready while the dash runs ----
// Reading the two files is 0.9 of the 2.4 seconds the Guide took to open. While the dash is up they stay in memory, 152 pages of the system's; as
// soon as a game starts they go. The program is a fresh one each time: it is read again after the Guide has closed
#define WARM_ROOM 900                       // pages that are free before: what the largest page needs, and then some
static volatile LONG g_warming;
static void Warm(void*)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    SkinLock();
    if (g_warm && !g_skinModule) {
        HANDLE module = NULL;
        if (LoadOwn("skin", &module) >= 0) { g_skinModule = module; g_skinLanguage = Language(); }
        else g_homeSince = 0;               // not again in this dash
    }
    SkinUnlock();
    if (!InterlockedCompareExchange(&g_earlyState, 1, 0)) {
        if (!g_warm || g_opening || g_framed || g_module) g_earlyState = 0;
        else { g_earlyPage = &kPages[0]; EarlyRead(NULL); }
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
    g_warming = 0;
}
static void Cool(void*)
{
    if (!g_warm && !g_opening && !g_framed) EarlyDrop();
    SkinLock();
    if (!g_skinWanted && g_skinModule && !g_skinTask) { g_skinClosed = GetTickCount(); g_skinTask = Task(SkinGone); }
    SkinUnlock();
    g_warming = 0;
}
void GuideTick()                            // from Watch, every 10 ms
{
    static DWORD next;
    const DWORD now = GetTickCount();
    if ((int)(now - next) < 0 || g_warming || !g_ready || !g_there[0]) return;
    next = now + 250;
    if (!DashRunning()) g_homeSince = 0;
    const bool home = g_homeSince && now - g_homeSince > 3000;
    if (home && !g_warm) {
        DWORD s[26] = { sizeof(s) };
        if (MmQueryStatistics(s) < 0 || s[14] < WARM_ROOM) return;
        g_warm = true;
    } else if (!home) g_warm = false;
    const bool idle = !g_opening && !g_framed && !g_module;
    void (*what)(void*) = g_warm ? idle && (!g_skinModule || !g_earlyState) ? Warm : NULL :
        idle && (g_early || (g_skinModule && !g_skinWanted && !g_skinTask)) ? Cool : NULL;
    if (!what) return;
    g_warming = 1;
    if (!Task(what)) { g_warming = 0; next = now + 5000; }
}

// Once per power-on, from a thread that can do file I/O
void GuideStart()
{
    MusicScanLink();
    for (int i = 0; i < PAGES * 2; i++) {   // with all languages or with the console's
        char path[64];
        FileName(path, "PrsmM:\\NXEfix\\", kPages[i / 2].file, i & 1 ? Language() : 0);
        if (GetFileAttributesA(path) != (DWORD)-1) g_there[i / 2] = true;
    }
    g_jk = GetFileAttributesA("PrsmM:\\NXEfix\\XenonJKLatin.xtt") != (DWORD)-1 && GetFileAttributesA("PrsmM:\\NXEfix\\XenonJKLatin.xttp1") != (DWORD)-1;
    if (!g_there[0]) return;
    Task(Load);
}
