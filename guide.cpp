// The 9199 (NXE) Guide beside 17559's own.
// HDD:\NXEfix\guide.xex is hud.xex 9199 moved to a free address, with its scenes in 17559's format and without imports
// (see guide\README.md). It is loaded once and its calls into xam and the kernel are connected here. xam keeps
// the stock hud.xex and one pointer to its message procedure; ours goes there and picks which Guide answers.
// Without the file nothing is changed.
#include "plugin.h"
#include "music.h"
#include <string.h>

extern "C" {
    BOOL MmIsAddressValid(void*);
    LONG XexLoadImage(const char* name, DWORD flags, DWORD version, HANDLE* module);
    LONG XexGetModuleHandle(const char* name, HANDLE* module);
    LONG XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
}

#define BASE        0x91A00000
#define IMPORTS     0x91A25000              // {count, entry, base}, then {address, kind, library, ordinal}
#define STOCK_PROC  0x81AA0B58              // xam: hud.xex's procedure, its module handle behind it
#define STOCK_VALUE 0x913E5930
struct Import { DWORD at; BYTE slot, kernel; WORD ordinal; };       // slot 0: an address, 1: a call stub of four words

typedef int (*Proc)(DWORD message, DWORD* a, DWORD b);
static Proc g_stock, g_nxe;
static HANDLE g_module;
static volatile bool g_ready;

// ---- threads that are in the 9199 Guide: its own and the ones that build its tabs ----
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

// ---- calls that changed or are gone ----
#define SCENES 16
static HANDLE g_scenes[SCENES];             // the latest ones it made
static DWORD g_nextScene;
static void Remember(HANDLE scene)          // in the place of one that is gone, so the main page isn't pushed out
{
    int i = 0;
    while (i < SCENES && g_scenes[i] && ((HANDLE (*)(HANDLE))0x817AF168)(g_scenes[i])) i++;    // XuiGetOuter: NULL for dead handles
    g_scenes[i < SCENES ? i : g_nextScene++ % SCENES] = scene;
}
static WCHAR g_ours[32];                    // "section://<our module>,", what the locators of its files begin with
static bool g_makeFrame;
static int SceneCreate(const WCHAR* base, const WCHAR* file, void* init, HANDLE* scene)     // for all of xam
{
    WCHAR frame[64];
    if (g_makeFrame && file && wcsstr(file, L"hudbkgnd.xur")) {
        ((int (*)(HANDLE, const WCHAR*, const WCHAR*, WCHAR*, DWORD))0x816C8A48)(g_module, L"skin", L"hudbkgnd.xur", frame, 64);
        LONG* slot = Enter();
        int r = ((int (*)(const WCHAR*, const WCHAR*, void*, DWORD, DWORD, HANDLE*))0x817C47D8)(base, frame, init, 0, 0, scene);
        Leave(slot);
        return r;                           // not one of the Guide's scenes: 17559's pages sit in it too
    }
    int length = wcslen(g_ours);
    bool ours = length && ((base && !wcsncmp(base, g_ours, length)) || (file && !wcsncmp(file, g_ours, length)));
    LONG* slot = ours ? Enter() : NULL;
    int r = ((int (*)(const WCHAR*, const WCHAR*, void*, DWORD, DWORD, HANDLE*))0x817C47D8)(base, file, init, 0, 0, scene);
    Leave(slot);
    if (!ours) return r;
    // No name is normal: after a button opened its page, XuiScene still tries the button's empty PressPath
    if (r >= 0) Remember(*scene);
    else if (file) LogNotify(0xE900000A, r, *(const DWORD*)file);       // and the first two letters of its name
    return r;
}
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
    if (!wcsncmp(file, L"sharedres://", 12)) { DynamicLocator(0, g_module, L"skin", file + 12, own, 128); file = own; }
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
static int StartRequest(DWORD app, DWORD message, DWORD* overlapped, void* data, DWORD size)
{
    if (app == 0xFC && message == 0x5804C) {        // FindGameOffers: 17559 refuses it and never completes it
        if (overlapped) { overlapped[0] = 1627; overlapped[1] = 0; overlapped[6] = 0x80004001; }
        return (int)0x80004001;
    }
    return ((int (*)(DWORD, DWORD, DWORD*, void*, DWORD))0x816A2F80)(app, message, overlapped, data, size);
}
// 9199 passes the user first, 17559 doesn't have that argument
static int FormatTime(DWORD, ULONGLONG time, WCHAR* to, DWORD room) { return ((int (*)(ULONGLONG, WCHAR*, DWORD))0x816BF0E8)(time, to, room); }
static int FormatDate(DWORD, ULONGLONG time, WCHAR* to, DWORD room) { return ((int (*)(ULONGLONG, WCHAR*, DWORD))0x816BED50)(time, to, room); }
static int Zero() { return 0; }
static int NotFound() { return 1168; }                      // reminders
static int Failed() { return (int)0x80004005; }             // store departments
static int DepartmentList(DWORD, void**, void*, DWORD* overlapped)
{
    if (overlapped) { overlapped[0] = 1627; overlapped[6] = 0x80004005; }
    return 1627;
}
static int ShowMessenger(DWORD user, DWORD) { return ((int (*)(DWORD))0x816C2210)(user); }                                  // quick chat
static int ShowStore(DWORD user, DWORD)     // r7 and r8 were left as they were
{
    return ((int (*)(DWORD, DWORD, ULONGLONG, DWORD, DWORD, DWORD))0x816C6D30)(user, 0, 0, ~0u, ~0u, 0);
}

static const struct { WORD ordinal; void* to; } kOurs[] = {
    { 842, (void*)RegisterClass_ }, { 587, (void*)RegisterSysApp }, { 588, (void*)UnregisterSysApp }, { 798, (void*)DynamicLocator }, { 834, (void*)LoadTexts },
    { 487, (void*)FormatTime }, { 488, (void*)FormatDate }, { 503, (void*)StartRequest },
    { 550, (void*)Zero }, { 766, (void*)ShowMessenger }, { 957, (void*)ShowStore },
    { 1400, (void*)NotFound }, { 1403, (void*)NotFound }, { 1404, (void*)NotFound },
    { 1801, (void*)LiveSetting }, { 1900, (void*)DepartmentList }, { 1901, (void*)Failed },
};

static int Connect()                        // how many couldn't be
{
    const DWORD* head = (const DWORD*)IMPORTS;
    if (!MmIsAddressValid((void*)head) || head[2] != BASE || head[0] > 1000) return -1;
    HANDLE xam = NULL, kernel = NULL;
    if (XexGetModuleHandle("xam.xex", &xam) < 0 || XexGetModuleHandle("xboxkrnl.exe", &kernel) < 0) return -2;
    const Import* list = (const Import*)(head + 3);
    int missing = 0;
    for (DWORD i = 0; i < head[0]; i++) {
        const Import& m = list[i];
        void* to = NULL;
        for (int k = 0; !m.kernel && k < sizeof(kOurs) / sizeof(kOurs[0]); k++) if (kOurs[k].ordinal == m.ordinal) to = kOurs[k].to;
        if (!to && (XexGetProcedureAddress(m.kernel ? kernel : xam, m.ordinal, &to) < 0 || !to)) {
            LogNotify(0xE9000001, (m.kernel << 16) | m.ordinal, m.at);
            missing++;
            continue;
        }
        if (!m.slot) { XamPut(m.at, (DWORD)to); continue; }
        XamPut(m.at, 0x3D600000 | ((DWORD)to >> 16));           // lis r11, to@h
        XamPut(m.at + 4, 0x616B0000 | ((DWORD)to & 0xFFFF));    // ori r11, r11, to@l
        XamPut(m.at + 8, 0x7D6903A6);                           // mtctr r11
        XamPut(m.at + 12, 0x4E800420);                          // bctr
    }
    return missing;
}

// ---- its skin ----
// xam's XUI looks a visual up as prefix + name first and as plain name after. The prefix is asked from the scene around
// the control, which 9199's can't answer: it is ours while the 9199 Guide is running and below the scenes it made
// (its tabs are filled from timers).
static const WCHAR kPrefix[] = L"nxe_";
static bool g_skin;
#define HUD_OBJECT 0x81AA2160               // xam's Guide host; its frame scene's object
#define HUD_FRAME 0x81A9DE68

static HANDLE g_panel;                      // the panel in 9199's frame (its picture asks too)
static bool Below(HANDLE object)
{
    for (int depth = 0; object && depth < 32; depth++) {
        if (object == g_panel) return true;
        for (int i = 0; i < SCENES; i++) if (g_scenes[i] == object) return true;
        HANDLE parent = NULL;
        if (((int (*)(HANDLE, HANDLE*))0x817BCC38)(object, &parent) < 0) break;
        object = parent;
    }
    return false;
}

static const WCHAR* PrefixHook(HANDLE object)
{
    if (g_skin && (Inside() || Below(object))) return kPrefix;
    DWORD message[16];                      // as xam does it
    const WCHAR* prefix;
    ((void (*)(void*, const WCHAR**))0x817E16F8)(message, &prefix);
    HANDLE outer = ((HANDLE (*)(HANDLE))0x817AF168)(object);
    return ((int (*)(HANDLE, void*))0x817B3D98)(outer, message) < 0 ? NULL : prefix;
}

static bool Hook(DWORD at, DWORD original, DWORD stub, void* function, DWORD call = 0)     // stubs: behind music.cpp's
{
    const DWORD* s = (const DWORD*)stub;
    if (*(DWORD*)at != original || s[0] || s[1] || s[2] || s[3]) return false;
    DWORD to = (DWORD)function;
    XamPut(stub, 0x3D600000 | (to >> 16));
    XamPut(stub + 4, 0x616B0000 | (to & 0xFFFF));
    XamPut(stub + 8, 0x7D6903A6);
    XamPut(stub + 12, 0x4E800420);
    XamPut(at, 0x48000000 | ((stub - at) & 0x03FFFFFC) | call);
    return true;
}

static void Skin(bool load)                 // in memory only while the Guide is open
{
    if (g_skin == load) return;
    if (load) {
        WCHAR file[64];
        DynamicLocator(0, g_module, L"skin", L"skin.xur", file, 64);
        int r = ((int (*)(const WCHAR*, const WCHAR*))0x817C62C0)(file, kPrefix);
        LogNotify(0xE9000008, r, GetCurrentThreadId());
        g_skin = true;                      // also after a failure: part of it may be there
    } else {
        ((void (*)(const WCHAR*))0x817C6170)(kPrefix);
        g_skin = false;
        memset(g_scenes, 0, sizeof(g_scenes));
    }
}

// 9199's typeface. Same letters in both of its files; the small one has no Japanese and no Korean.
static void Font(bool ours)
{
    static bool known, used;
    if (ours == used) return;
    if (ours) {                             // a font is made each time to see that the file can be read: without one there is no text
        MusicScanLink();                    // the title that was running then may be gone, and its drives with it
        HANDLE font = NULL;
        int r = 0;
        if (!known) {
            int language = ((int (*)(DWORD))0x81699010)(0);
            bool jk = language == 2 || language == 7;
            struct { const WCHAR* name; const WCHAR* file; const WCHAR* patch; DWORD adjust; const WCHAR* fallback; } face = { L"nxe",
                jk ? L"file://PrsmM:/NXEfix/XenonJKLatin.xtt" : L"file://PrsmM:/NXEfix/XenonCLatin.xtt",
                jk ? L"file://PrsmM:/NXEfix/XenonJKLatin.xttp1" : L"file://PrsmM:/NXEfix/XenonCLatin.xttp1", 0, NULL };
            r = ((int (*)(void*, BOOL))0x817DEA18)(&face, FALSE);
            known = r >= 0;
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
// it at its start and keeps it. For the 9199 Guide it makes it again from 9199's file (with the Kinect part and two elements
// its code can't do without), and from its own when that closes or a 17559 page is opened from it. No page sits in it then.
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
static int Nxe(DWORD message, DWORD* a, DWORD b)
{
    LONG* slot = Enter();
    int r = g_nxe(message, a, b);
    Leave(slot);
    return r;
}

// ---- which one answers ----
// xam opens an application like this (xam 17559, 816CE108 and 816CD988): opening animation, 80000004 on a loader thread,
// 8000000C there, then on the Guide's thread 8000000B, 80000008 and 8000000A once per frame. When another one is opened
// on top: 80000009 (save), 80000003, 80000005, and later 80000004 again with what was saved. Closing: 80000003,
// 80000005, closing animation. Everything else is a broadcast and comes on any thread: no XUI calls for those.
#define SAVED_OURS  0x4E580000              // in the first word (the page) of what 80000009 saves
static bool g_next;                         // the application that is being opened becomes ours
static int g_failures;

static bool Look(bool ours)                 // on the Guide's thread only, while no page is in the frame
{
    if (ours) {
        Skin(true);
        if (Reframe(true)) { Font(true); return true; }
    }
    Reframe(false);
    Font(false);
    Skin(false);
    return !ours;
}

// xam: before the opening animation, and before an application on top of another one is loaded
static void OpeningHook(void* hud, DWORD user)
{
    const BYTE* app = *(const BYTE**)0x81AA20F4;
    const DWORD* p = *(const DWORD**)0x81AA20F8;            // {?, user, page, ..} or NULL: the Guide button
    g_next = g_ready && g_failures < 2 && app && !strcmp((const char*)app + 0x20, "hud.xex") && (!p || p[2] == 0) && DashRunning();
    if (!Look(g_next)) g_next = false;
    ((void (*)(void*, DWORD))0x81693E08)(hud, user);        // the gamer picture: of the new frame
}
// xam: after the closing animation
static void ClosedHook()
{
    Look(false);
    ((void (*)())0x816C9AB8)();
}

static int GuideProc(DWORD message, DWORD* a, DWORD b)
{
    static bool nxe;                        // the Guide that is open, or was last
    if (message == 0x80000004) {            // open: {1 new or 2 as it was, parameters or what was saved, module, user}
        DWORD* p = (DWORD*)a[1];
        bool fresh = (a[0] & 1) != 0;
        if (fresh) nxe = g_next;
        else {                              // another page of hud.xex may have been open in between
            nxe = p && (p[0] & 0xFFFF0000) == SAVED_OURS;
            if (nxe) p[0] &= 0xFFFF;
        }
        g_next = false;
        if (nxe) {
            DWORD open[4] = { a[0], (DWORD)(fresh && p ? p + 1 : p), (DWORD)g_module, a[3] };
            int r = Nxe(message, open, b);
            LogNotify(0xE9000002, r, a[0]);
            if (r >= 0 || !fresh) return r;
            g_failures++;
            nxe = false;                    // its look goes at 8000000B, this is the wrong thread
        }
        return g_stock(message, a, b);
    }
    if (message == 0x8000000B) Look(nxe);
    if (!nxe) return g_stock(message, a, b);
    if (message == 0x80000008) {
        LogNotify(0xE9000003, 0, 0);
        DWORD user = ((DWORD (*)())0x81692440)();           // 17559 asks again who has the Guide, 9199 doesn't
        BYTE* guide = *(BYTE**)0x91A23F70;
        if (guide && user < 4) *(DWORD*)(guide + 0x48) = user;
    }
    // Its application object is missing when a broadcast comes before the open: it would read through NULL
    int r = *(void* volatile*)(BASE + 0x23F70) ? Nxe(message, a, b) : 0;
    if (message == 0x80000009 && r >= 0 && a) a[0] |= SAVED_OURS;
    if (message == 0x80000005) {
        memset(g_scenes, 0, sizeof(g_scenes));
        // Back to an application below this one: nothing asks us if that is not a hud.xex page.
        // Something opened on top: OpeningHook decides. Closing: ClosedHook, after the animation.
        if (!*(DWORD*)0x81AA210C && *(DWORD*)0x81AA20E0 == 16 && *(DWORD*)0x81AA2128) Look(false);
    }
    if (message == 0x80000008 || message == 0x80000005) {
        LogNotify(message == 0x80000008 ? 0xE9000004 : 0xE9000005, r, 0);
        if (r < 0 && message == 0x80000008) g_failures = 2;     // the stock one from the next press on
    }
    return r;
}

static void Load(void*)                     // a xam task: the module belongs to the system, not to the dash
{
    const DWORD* stock = (const DWORD*)STOCK_PROC;
    for (int i = 0; i < 100 && !(stock[0] && stock[1]); i++) Sleep(100);
    if (stock[0] != STOCK_VALUE || !stock[1]) { LogNotify(0xE9000000, 1, stock[0]); return; }
    LONG r = XexLoadImage("\\Device\\Harddisk0\\Partition1\\NXEfix\\guide.xex", 8, 0, &g_module);
    LogNotify(0xE9000000, r, (DWORD)g_module);
    if (r < 0) return;
    int missing = Connect();
    if (missing) { LogNotify(0xE9000006, missing, 0); return; }
    int ok = ((int (*)(HANDLE, DWORD, DWORD))((const DWORD*)IMPORTS)[1])(g_module, 1, 0);       // its DllMain
    LogNotify(0xE9000007, ok, (DWORD)g_nxe);
    if (!ok || !g_nxe) return;
    WCHAR file[64];
    DynamicLocator(0, g_module, L"", L"", file, 64);
    wcsncpy(g_ours, file, wcschr(file, ',') + 1 - file);
    if (!Hook(0x817E1CF0, 0x7D8802A6, 0x81A7F400, PrefixHook) || !Hook(0x817C4A58, 0x7CC83378, 0x81A7F410, SceneCreate) ||
        !Hook(0x816CE4A0, 0x4BFC5969, 0x81A7F420, OpeningHook, 1) || !Hook(0x816CE3B4, 0x4BFFB705, 0x81A7F430, ClosedHook, 1)) {
        LogNotify(0xE9000006, 0, 1);
        return;
    }
    g_stock = (Proc)stock[0];
    g_ready = true;
    XamPut(STOCK_PROC, (DWORD)GuideProc);
}

// Once per power-on, from a thread that can do file I/O
void GuideStart()
{
    MusicScanLink();
    if (GetFileAttributesA("PrsmM:\\NXEfix\\guide.xex") == (DWORD)-1) return;
    DWORD attributes[2] = { 0x04000000, 0 };
    HANDLE task = NULL;
    LONG r = ((LONG (*)(void (*)(void*), void*, const DWORD*, HANDLE*))0x816BA440)(Load, NULL, attributes, &task);
    if (r < 0) LogNotify(0xE9000000, r, 0);
    else if (task) ((void (*)(HANDLE))0x816B7B80)(task);
}
