// The pages of "Rip CD": ripcd.xex. The plugin (cdrip.cpp) loads it into the dash's memory, when Rip CD is chosen; it stays as long as the dash.
// cdrip.xex is in memory only while these pages are: from the opening of the first (SelectProc) to End(). See the notes there.
// The pages are the dash's own (music\\1020_ripCDlist, 1021_RipProgress) and run Microsoft's code; it gets
// - the names, written where that code keeps what xam says about the disc, and into xam's own CD source, where they stay for this disc;
// - between the two pages a popup with the format and the editions of the CD: 1021's page with the value picker of 9199's Family Timer and
//   the list style of its arcade collection, which has a picture;
// - in place of the object with its ripping threads one that only holds the progress of cdrip.
// Everything of the dash's runs on its UI thread, which also makes all calls to cdrip after opening and before closing.
#include <xtl.h>
#include "barrier.h"
#include <stddef.h>
#include <string.h>
#include "ripcd.h"
#include "cdrip.h"

extern "C" {
    LONG XexLoadImage(const char* name, DWORD flags, DWORD version, HANDLE* module);
    LONG XexGetProcedureAddress(HANDLE module, DWORD ordinal, void** address);
    LONG XexUnloadImage(HANDLE module);
    int _fltused = 1;                       // the C library's own, as its _strnicmp, brings its number formats, locales and heap along
}
static const RipHost* g_host;
#define malloc(n) g_host->Alloc(n)
#define free(p)   g_host->Free(p)

// ---- dash.xex 9199 ----
#define ChildByName   ((int (*)(DWORD, const WCHAR*, DWORD*))0x92189FE8)
#define SetTimer_     ((int (*)(DWORD, DWORD, DWORD))0x92193ED8)
#define KillTimer_    ((int (*)(DWORD, DWORD))0x92193F98)
#define ClassPart     ((BYTE* (*)(DWORD, DWORD))0x921D9F40)
#define CopyString    ((int (*)(WCHAR**, const WCHAR*))0x92179590)
#define SetText_      ((int (*)(DWORD, const WCHAR*))0x922CF0E0)
#define SetItemText   ((int (*)(DWORD, int, const WCHAR*))0x9229C660)
#define SetShow       ((int (*)(DWORD, int))0x922DF968)
#define InsertItems   ((int (*)(DWORD, int, int))0x9224BFC8)
#define CurSel        ((int (*)(DWORD, void*))0x9222E9B8)
#define CheckedItems  ((int (*)(DWORD))0x92236668)
#define NavigateBack  ((int (*)(DWORD*, int))0x921F94C8)
#define OpenScene     ((int (*)(DWORD, DWORD, const WCHAR*, void*))0x9222B798)
#define BasePath      ((DWORD (*)(DWORD))0x9222E960)
#define DashText      ((const WCHAR* (*)(void*, int))0x9222F078)     // Strings.xus of music
#define MusicTexts    (*(void**)0x927F0D40)                          // a pointer: the table is at 92813E50
#define CommonText    ((const WCHAR* (*)(int))0x921F60E0)            // the dash's own strings: dashcomm\\dashStrings.xus
#define MemoryText(i) ((const WCHAR* (*)(void*, int))0x922AD8F0)(*(void**)0x927F2474, i)    // Strings.xus of memory and of gamer: each is
#define GamerText(i)  ((const WCHAR* (*)(void*, int))0x922E49D0)((void*)0x9284BDEC, i)      // read when it is first asked for (921F56E0)
#define DashAlloc     ((void* (*)(DWORD))0x92144098)
#define MusicBusy     ((int (*)())0x92238108)
#define LockPlayer    ((int (*)(DWORD))0x921E8C30)                   // xam 7004C: stops the music, it can't start until 7004D (the page's end)
#define UnlockPlayer  ((int (*)(DWORD))0x921E8CA8)                   // 7004D
#define StockProgress ((int (*)(DWORD*, DWORD*))0x92236428)
#define StockList     ((int (*)(DWORD*, DWORD*))0x92235850)
#define DeleteItems   ((int (*)(DWORD, int, int))0x9224C010)
#define SetCurSel     ((int (*)(DWORD, int))0x92217D30)
#define IsChecked     ((int (*)(DWORD, int))0x92196960)
#define CreateObject  ((int (*)(const WCHAR*, DWORD*))0x92184AA8)
#define DestroyObject ((int (*)(DWORD))0x92184B18)
#define AddChild      ((int (*)(DWORD, DWORD))0x92189888)
#define SetBounds     ((int (*)(DWORD, float, float))0x9218CC30)
#define SetPosition   ((int (*)(DWORD, float*))0x92189CB8)
#define SetFocus_     ((int (*)(DWORD, DWORD))0x9218DA68)
#define FocusIn       ((DWORD (*)(DWORD))0x9218C4D0)                 // the focused element, if it is this one or in it
#define DashFree      ((void (*)(void*))0x921440A0)
#define StockRip      ((int (*)(DWORD*, DWORD, DWORD*))0x92236710)
#define StockWorker   ((int (*)(DWORD*, BYTE*))0x92235A40)
#define StockTick     ((int (*)(DWORD*))0x922355A0)
#define StockDrop     ((int (*)(DWORD*))0x92235730)
#define StockCount    ((int (*)(DWORD*))0x922348E8)
#define ELEMENT_CLASS (*(DWORD*)0x92807010)
#define CONTROL_CLASS (*(DWORD*)0x9280701C)
#define SCENE_CLASS   (*(DWORD*)0x92807024)
#define LIST_CLASS    (*(DWORD*)0x9280705C)

#define MODULE   "\\Device\\Harddisk0\\Partition1\\NXEfix\\cdrip.xex"
#define SETTINGS "PrsmM:\\NXEfix\\cdrip.ini"
#define ROOT     "PrsmM:\\Music"

// What the dash keeps about the disc (100400 bytes): the album record at +180, song records of 984 bytes from +1000 on
#define ALBUM_TITLE(d)  ((WCHAR*)((d) + 752))
#define ALBUM_ARTIST(d) ((WCHAR*)((d) + 836))
#define ALBUM_KNOWN(d)  (*(DWORD*)((d) + 996))      // 0: it asks for the album's name before it rips
#define SONG(d, i)      ((d) + 1000 + 984 * (i))
#define SONG_TIME(d, i) (*(DWORD*)(SONG(d, i) + 976))                // ms
#define SONGS(d)        (*(DWORD*)((d) + 100384))
#define CHOSEN(d)       (*(BYTE***)((d) + 100388))
#define CHOSEN_COUNT(d) (*(DWORD*)((d) + 100392))
// The members of the page objects: 1 its handle; 1020: 2 Rip CD, 3 title, 5 list, 7 X, 9 the disc;
// 1021: 2 title, 3 "1 of 9", 4 "Ripping CD", 5 circle, 6 list, 7 Done, 8 B, 9 the disc, 10 the ripping object

enum { XM_DESTROY = 10, XM_NOTIFY = 14, XM_INIT = 19, XM_NAV_RETURN = 26, XM_TRANSITION_START = 29, XM_TIMER = 39,
    XM_GET_ITEMCOUNT = 2012, XM_GET_TEXT = 2015, XM_GET_IMAGE = 2017 };
enum { NOTIFY_PRESS = 1, NOTIFY_SELCHANGED = 4 };
enum { BACK_FROM = 4 };                             // XM_TRANSITION_START: the page is left for one before it, and goes
#define TIMER 0x4344                                // of ours; the pages use 0 and 1

enum Stage { NONE, LOADING, OPEN, CLOSING };
enum Phase { WAITING, LIST, EMPTY, LOST };          // of the popup: the lookup runs (or the rip is about to start), editions, none, no disc
#define EDITIONS 32
struct Picture { void* data; WCHAR url[28]; };
struct Edition { CdRipEdition text; Picture cover; bool asked; };
static struct {
    volatile LONG stage, want;                      // want: 1 while it loads: there are pages for it; 0: they have gone; 2: it is theirs
    volatile bool broken;                           // cdrip.xex isn't there or doesn't work
    DWORD began;
    HANDLE module;
    const CdRipApi* api;
    CdRip* rip;
    CdRipState state;
    DWORD number;                                   // DISC when it was opened
    DWORD page;                                     // DISC when 1020 read its songs
    bool begin;                                     // a page wants a session
    bool applied;                                   // 1020 shows the names
    bool sent;                                      // cdrip has been told the edition
    bool wrote;                                     // songs were added
    DWORD* select;                                  // the page 1020
    bool pressed;
    DWORD* popup;                                   // the popup
    DWORD wait;                                     // the animation in 1020
    DWORD format, legend;                           // of the popup: its format row, the button A at the bottom
    int phase, rows;
    HRESULT lost;                                   // why the phase is LOST
    bool shown, touched, leaving;                   // it is on screen; the user has changed the format; it is closing
    bool go;                                        // A: rip as soon as cdrip is ready
    bool retried;                                   // the names of the chosen edition have been asked for once more
    LONG choice;
    int legendText;
    Edition* editions;
    BYTE* room;                                     // for one cover
    Picture large;                                  // of the edition in focus
    int at, looked;                             // the edition on the left, the one whose large cover has been asked for to the end
    DWORD rested;                                   // when the focus came there
    DWORD picture, noPicture;                       // the two controls there
    DWORD editionCount;
    DWORD* worker;                                  // the ripping object of 1021, ours
    BYTE* disc;
    bool started, finished;
    bool reading;                                   // the first song has begun: until then cdrip waits for cover and people, 30 s at most
    HRESULT refused;                                // what Start said, when it was no
    bool whole;                                     // cdrip rips all songs, also those behind the 64 it can be told
    volatile LONG turn, locked;                     // which rip this is, or that it has gone; the one the player has stopped for
    DWORD percent, wanted;                          // songs cdrip was asked for
} g;
static CRITICAL_SECTION g_player;                   // one StartThread at a time
static XOVERLAPPED g_overlapped;                    // of the message box
static MESSAGEBOX_RESULT g_result;
static volatile LONG g_format = CDRIP_FLAC;         // of the last rip
#define COVER_ROOM 0x40000
#define SLOW 10000                                  // ms: Rip CD doesn't wait longer for cdrip.xex, and is stock then

static bool CopyName(WCHAR* to, const WCHAR* from)      // true: it was another one
{
    bool other = false;
    int i = 0;
    for (; i < NAME - 1 && from[i]; i++) if (to[i] != from[i]) { to[i] = from[i]; other = true; }
    if (to[i]) { to[i] = 0; other = true; }
    return other;
}
static WCHAR* Add(WCHAR* p, WCHAR* end, const WCHAR* s) { while (*s && p < end) *p++ = *s++; *p = 0; return p; }
static WCHAR* AddNumber(WCHAR* p, WCHAR* end, DWORD v)
{
    WCHAR d[11];
    int i = 10;
    d[10] = 0;
    do d[--i] = (WCHAR)(L'0' + v % 10); while (v /= 10);
    return Add(p, end, d + i);
}
static void Format(WCHAR* to, int room, const WCHAR* format, const WCHAR* s)    // the one %s in the dash's texts
{
    WCHAR* end = to + room - 1;
    *to = 0;
    for (; *format && to < end; ) {
        if (format[0] == '%' && format[1] == 's') { to = Add(to, end, s); format += 2; }
        else { *to++ = *format++; *to = 0; }
    }
}
static bool Thread(LPTHREAD_START_ROUTINE function, void* parameter = NULL)
{
    DWORD id;
    HANDLE t = CreateThread(NULL, 0x10000, function, parameter, CREATE_SUSPENDED, &id);
    if (!t) return false;
    XSetThreadProcessor(t, 3);              // not where the dash draws
    ResumeThread(t);
    CloseHandle(t);
    return true;
}
static DWORD Child(DWORD scene, const WCHAR* name)
{
    DWORD h = 0;
    return ChildByName(scene, name, &h) >= 0 ? h : 0;
}
static void Move(DWORD h, float x, float y, float width, float height)
{
    float p[3] = { x, y, 0.0f };
    SetPosition(h, p);
    SetBounds(h, width, height);
}
// A control that the page doesn't have. Of an element: +4 its name; of a control: +8 Visual, +20 NavLeft, +24 NavRight, +28 NavUp,
// +32 NavDown. The style is looked up when the first items come or the page is first drawn
static DWORD Control(DWORD scene, const WCHAR* kind, const WCHAR* name, const WCHAR* visual, float x, float y, float width, float height)
{
    DWORD h = 0;
    if (CreateObject(kind, &h) < 0) return 0;
    BYTE* element = ClassPart(h, ELEMENT_CLASS);
    BYTE* control = ClassPart(h, CONTROL_CLASS);
    if (!element || !control) { DestroyObject(h); return 0; }
    CopyString((WCHAR**)(element + 4), name);
    CopyString((WCHAR**)(control + 8), visual);
    if (AddChild(scene, h) < 0) { DestroyObject(h); return 0; }
    Move(h, x, y, width, height);
    return h;
}

// ---- the names for xam: see cdinfo.cpp ----
static void LookAgain() { if (g_host->Pending()) CD[50] = ~DISC; }
static void TellXam()                       // the chosen album
{
    const DWORD disc = g.number;
    CdRipEdition* album = (CdRipEdition*)malloc(sizeof(CdRipEdition));
    CdRipTrack* track = (CdRipTrack*)malloc(sizeof(CdRipTrack));
    DWORD count = g.state.tracks, size = sizeof(Names) + count * sizeof(((Names*)0)->track[0]);
    if (album && track && count && count < 100 && disc == DISC && g.api->GetAlbum(g.rip, album) == S_OK) {
        Names* n = (Names*)malloc(size);
        if (n) {
            n->disc = disc;
            n->tracks = count;
            CopyName(n->album, album->title);
            CopyName(n->artist, album->artist);
            for (DWORD i = 0; i < count; i++) {
                track->title[0] = track->artist[0] = 0;
                g.api->GetTrack(g.rip, i, track);
                CopyName(n->track[i].title, track->title);
                CopyName(n->track[i].artist, track->artist[0] ? track->artist : album->artist);
            }
            g_host->Post(n);
            free(n);
        }
    }
    free(album);
    free(track);
}

// ---- the session: cdrip.xex in memory ----
// Begin() when 1020 opens, that is when Rip CD is chosen; End() when the last of the pages goes, when the rip is over in whatever way,
// when the disc is taken out, or when the module has come too late. Nothing leads into it afterwards:
// - It is called through g.api only, by SessionThread before stage is OPEN, by the UI thread while it is OPEN, and by End(). The one who
//   ends it takes OPEN away first, and that is always the UI thread itself, so none of its calls is under way. SessionThread ends one
//   that nobody waits for any more without making it OPEN.
// - Its threads end in Close(), which waits for them. The threads made here run code of this module.
// - No hook, table or message function of the dash's or xam's is given an address in it; the hooks lead here or to the plugin. Texts,
//   covers and names are copied, the texts of a message box are this module's.
// - End() forgets module, table and object before it unloads.
static bool Begins(const char* text, const char* word)      // in any case
{
    while (*word) if ((*text++ | 32) != (*word++ | 32)) return false;
    return true;
}
static void ReadFormat()
{
    char text[64];
    DWORD got = 0;
    HANDLE f = CreateFileA(SETTINGS, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    ReadFile(f, text, sizeof(text) - 1, &got, NULL);
    CloseHandle(f);
    text[got] = 0;
    if (!Begins(text, "Format=")) return;
    g_format = Begins(text + 7, "WAV") ? CDRIP_WAV : Begins(text + 7, "Opus") ? CDRIP_OPUS : CDRIP_FLAC;
}
static void WriteFormat()
{
    static const char* const kLine[] = { "Format=WAV\r\n", "Format=FLAC\r\n", "Format=Opus\r\n" };
    const char* line = kLine[g_format];
    DWORD done;
    HANDLE f = CreateFileA(SETTINGS, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, line, strlen(line), &done, NULL);
    CloseHandle(f);
}
static void FreeEditions()
{
    if (g.editions) for (DWORD i = 0; i < g.editionCount; i++) free(g.editions[i].cover.data);
    free(g.large.data);
    free(g.editions);
    memset(&g.large, 0, sizeof(g.large));
    free(g.room);
    g.editions = NULL;
    g.room = NULL;
    g.editionCount = 0;
}
static void End()                           // on a thread of its own: Close waits for the drive. stage is CLOSING
{
    const bool wrote = g.wrote;
    const CdRipApi* api = g.api;
    CdRip* rip = g.rip;
    HANDLE module = g.module;
    g.api = NULL;
    g.rip = NULL;
    g.module = NULL;
    if (rip) api->Close(rip);
    if (module) XexUnloadImage(module);
    FreeEditions();
    InterlockedExchange(&g.stage, NONE);
    if (wrote) g_host->Scan();
}
static DWORD WINAPI EndThread(LPVOID) { End(); return 0; }

static DWORD WINAPI SessionThread(LPVOID)     // loads it and opens the disc: neither holds up the dash
{
    const CdRipApi* (*get)(DWORD) = NULL;
    g.number = DISC;
    g_host->Link();
    ReadFormat();
    bool ok = XexLoadImage(MODULE, 9, 0, &g.module) >= 0;       // 9: a DLL of the title, see cdrip.cpp
    if (!ok) g.module = NULL;
    ok = ok && XexGetProcedureAddress(g.module, 1, (void**)&get) >= 0 && get && (g.api = get(CDRIP_VERSION)) != NULL &&
        g.api->version == CDRIP_VERSION && g.api->size >= offsetof(CdRipApi, StartMore) && (g.api->flags & CDRIP_AGAIN) && g.api->Open(&g.rip) >= 0 && g.rip;
    if (ok) {
        if (InterlockedCompareExchange(&g.want, 2, 1) == 1) { InterlockedExchange(&g.stage, OPEN); return 0; }
        InterlockedExchange(&g.stage, CLOSING);     // nobody waits any more: the UI thread never sees it OPEN
    } else {
        g_host->Log(0xEA000000, g.module != NULL, g.api != NULL);
        g.broken = true;
        g.rip = NULL;
        InterlockedExchange(&g.stage, CLOSING);
    }
    End();
    return 0;
}
static void Begin()                         // stage is NONE
{
    g.want = 1;
    g.broken = g.applied = g.sent = g.wrote = false;
    memset(&g.state, 0, sizeof(g.state));
    g.began = GetTickCount();
    g.stage = LOADING;
    if (!Thread(SessionThread)) { g.broken = true; g.stage = NONE; }
}
static void Finish()                        // it has done its work, or the disc has gone
{
    if (InterlockedCompareExchange(&g.stage, CLOSING, OPEN) != OPEN) return;
    g.began = GetTickCount();
    if (!Thread(EndThread)) End();
}
static void Release()                       // the same, also if it is still coming in
{
    if (g.stage == LOADING && InterlockedCompareExchange(&g.want, 0, 1) == 1) return;     // SessionThread unloads it again
    while (g.stage == LOADING && g.want == 2) Sleep(0);        // it is just being handed over
    Finish();
}
static void Drop() { if (!g.select && !g.popup && !g.worker) Release(); }      // a page has gone
static void Serve() { if (g.stage == NONE && g.begin && !g.broken) { g.begin = false; Begin(); } }
static bool Open() { if (g.stage != OPEN) return false; __lwsync(); return true; }
static bool Poll() { return Open() && g.api->GetState(g.rip, &g.state) >= 0; }

// ---- errors ----
static HRESULT Why() { return g.number != DISC ? HRESULT_FROM_WIN32(ERROR_MEDIA_CHANGED) : g.state.error; }     // reading fails before xam says so
static const WCHAR kClock[] = L"The date and time of the console are wrong. Set them in System Settings.";     // the servers' certificates aren't valid then
static const WCHAR* There(const WCHAR* text) { return text ? text : L""; }     // 9199's words, in the language of the console
static bool ShowError(HRESULT error)        // false: not now, the Guide is open
{
    static const WCHAR* ok;                 // these are read while the box is there
    static WCHAR ejected[64];
    if (!XHasOverlappedIoCompleted(&g_overlapped)) return false;
    ok = There(CommonText(84));
    const WCHAR* text;
    int i = 0;
    switch (HRESULT_CODE(error)) {
        case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL:
            text = MemoryText(112); break;                      // The destination device does not have enough space.
        case ERROR_NOT_READY: case ERROR_NO_MEDIA_IN_DRIVE: case ERROR_MEDIA_CHANGED: case ERROR_DEVICE_NOT_CONNECTED:
            text = There(CommonText(138));                      // The CD was ejected. (To continue playing this content, insert the CD.)
            while (i < 62 && text[i] && text[i] != '.' && text[i] != 0x3002) { ejected[i] = text[i]; i++; }
            if ((ejected[i] = text[i]) != 0) ejected[i + 1] = 0;
            text = ejected;
            break;
        case ERROR_CRC: case ERROR_READ_FAULT: case ERROR_SECTOR_NOT_FOUND: case ERROR_IO_DEVICE: case ERROR_DISK_CORRUPT:
            text = CommonText(33); break;                       // Can't read this disc. It may be scratched or dirty. ..
        case ERROR_HOST_UNREACHABLE:
            text = CommonText(156); break;                      // Your network connection was disconnected or has timed out. ..
        case ERROR_TIME_SKEW:
            text = kClock; break;
        default:
            text = MemoryText(108);                             // There was a problem performing that action.
    }
    memset(&g_overlapped, 0, sizeof(g_overlapped));
    if (XShowMessageBoxUI(XUSER_INDEX_ANY, DashText(MusicTexts, 58), There(text), 1, &ok, 0, XMB_ERRORICON, &g_result, &g_overlapped) != ERROR_IO_PENDING) return false;
    g_host->Log(0xEA000001, error, g.state.done);
    return true;
}

// ---- the page 1020: the songs of the disc ----
static bool ShowNames(DWORD* s, bool shown = false)     // over the "Track 01" that xam gave. shown: once more, there may be better ones
{
    BYTE* d = (BYTE*)s[9];
    CdRipEdition* album = (CdRipEdition*)malloc(sizeof(CdRipEdition));
    CdRipTrack* track = (CdRipTrack*)malloc(sizeof(CdRipTrack));
    const bool known = album && track && g.api->GetAlbum(g.rip, album) == S_OK;
    if (known) {
        bool other = CopyName(ALBUM_TITLE(d), album->title);
        other |= CopyName(ALBUM_ARTIST(d), album->artist);
        ALBUM_KNOWN(d) = 1;
        for (DWORD i = 0; i < SONGS(d) && i < g.state.tracks; i++) {
            track->title[0] = track->artist[0] = 0;
            if (g.api->GetTrack(g.rip, i, track) < 0 || !track->title[0]) continue;
            WCHAR* name = (WCHAR*)(SONG(d, i) + 572);
            other |= CopyName(name, track->title);                                                  // + 80 artist, + 160 album, + 240 its artist
            other |= CopyName(name + 40, track->artist[0] ? track->artist : album->artist);
            CopyName(name + 80, album->title);
            CopyName(name + 120, album->artist);
            SetItemText(s[5], i, name);
        }
        WCHAR head[NAME + 40];
        Format(head, NAME + 40, DashText(MusicTexts, 34), ALBUM_TITLE(d));
        SetText_(s[3], head);
        if (other || !shown) TellXam();
    }
    free(album);
    free(track);
    return known;
}
static void NumberNames(DWORD* s)           // "None": the names cdrip gives, "Track 01", in place of those xam may have from Now Playing
{
    BYTE* d = (BYTE*)s[9];
    typedef const WCHAR* (*Text)(DWORD, int);           // xam's words for a CD without names: 0 "Track %02d", 1 "Unknown Album %04d/..", 4 artist
    const BYTE* library = (const BYTE*)CD[1];
    const Text get = *(const Text*)(library + 33944);
    const DWORD context = *(const DWORD*)(library + 33948);
    const WCHAR* song = get(context, 0);
    const WCHAR* album = get(context, 1);
    const WCHAR* artist = get(context, 4);
    if (!song || !album || !artist) return;
    WCHAR* title = ALBUM_TITLE(d);
    int n = 0;
    for (; n < NAME - 1 && album[n] && album[n] != '%'; n++) title[n] = album[n];
    while (n && title[n - 1] == ' ') n--;
    title[n] = 0;
    CopyName(ALBUM_ARTIST(d), artist);
    for (DWORD i = 0; i < SONGS(d); i++) {
        WCHAR* name = (WCHAR*)(SONG(d, i) + 572);
        WCHAR *p = name, *end = name + NAME - 1;
        const WCHAR* f = song;
        for (; *f && *f != '%' && p < end; f++) *p++ = *f;
        if (*f == '%') while (*f && *f++ != 'd') {}
        if (i < 9) p = Add(p, end, L"0");
        Add(AddNumber(p, end, i + 1), end, f);
        CopyName(name + 40, artist);
        CopyName(name + 80, title);
        CopyName(name + 120, artist);
    }
}
static bool Collect(DWORD* s)               // the checked songs, as 92236710 does it before it opens 1021
{
    BYTE* d = (BYTE*)s[9];
    DashFree(CHOSEN(d));
    CHOSEN_COUNT(d) = 0;
    CHOSEN(d) = (BYTE**)DashAlloc(4 * SONGS(d));
    if (!CHOSEN(d)) return false;
    for (DWORD i = 0; i < SONGS(d); i++) if (IsChecked(s[5], i)) CHOSEN(d)[CHOSEN_COUNT(d)++] = SONG(d, i);
    return CHOSEN_COUNT(d) != 0;
}
// The page has the songs of the disc it was opened with. When that comes back it can go on, but not with another one
static bool OtherDisc()                     // the lookup is over
{
    if (!g.select || g.page == g.number || !g.state.tracks) return false;
    BYTE* d = (BYTE*)g.select[9];
    if (SONGS(d) != g.state.tracks) return true;
    CdRipTrack* track = (CdRipTrack*)malloc(sizeof(CdRipTrack));
    if (!track) return false;
    bool other = false;
    for (DWORD i = 0; i < SONGS(d) && !other; i++)
        other = g.api->GetTrack(g.rip, i, track) >= 0 && SONG_TIME(d, i) / 1000 + 2 - track->seconds > 4;
    free(track);
    if (!other) g.page = g.number;
    return other;
}
static bool Slow() { return (g.stage == LOADING || g.stage == CLOSING) && GetTickCount() - g.began > SLOW; }
static void SelectTick(DWORD* s)
{
    LookAgain();
    if (g.popup || g.worker) return;
    Serve();
    if (Poll()) {
        if (g.number != DISC) Finish();     // taken out
        else if (g.state.status == CDRIP_CHOOSE_EDITION) g.api->ChooseEdition(g.rip, 0);     // for the list; the popup asks
        else if (g.state.status == CDRIP_READY && !g.applied) { g.applied = true; if (!OtherDisc()) ShowNames(s); }
    }
    const bool looking = Open() ? g.state.status < CDRIP_CHOOSE_EDITION || (!g.applied && g.state.status == CDRIP_CHOOSE_EDITION) :
        (g.begin || g.stage == LOADING) && !g.broken && !Slow();
    if (g.wait) SetShow(g.wait, looking);
    if (!g.pressed) return;
    if (g.broken || Slow()) {               // stock
        DWORD handled = 0;
        g.pressed = false;
        if (!g.broken) Release();           // when it does come it is unloaded at once
        g.broken = true;
        g.begin = false;
        StockRip(s, s[2], &handled);
    } else if (g.stage != LOADING) {
        g.pressed = false;
        if (Open() && g.state.status == CDRIP_FAILED) Finish();     // the popup begins another one
        if (Collect(s) && OpenScene(s[1], BasePath(s[1]), L"1021_RipProgress.xur", &g) < 0) ShowError(E_FAIL);
    }
}
static int SelectProc(DWORD* s, DWORD* m)
{
    const DWORD* p = (const DWORD*)m[4];
    switch (m[1]) {
        case XM_INIT: {
            int r = StockSelect(s, m);
            if (r < 0 || !s[9] || !SONGS((BYTE*)s[9])) return r;            // no CD
            g.select = s;
            g.pressed = g.broken = g.applied = false;
            g.page = DISC;
            g.began = GetTickCount();
            g.begin = true;
            g.wait = Control(s[1], L"XuiControl", L"ripWait", L"Loading_Large", 180.0f, 280.0f, 96.0f, 96.0f);
            Serve();
            SetTimer_(s[1], TIMER, 100);
            return r;
        }
        case XM_TIMER:
            if (s != g.select || p[0] != TIMER) break;
            m[2] = 1;
            SelectTick(s);
            return 0;
        case XM_NOTIFY:
            if (s != g.select || g.broken || p[0] != NOTIFY_PRESS || (p[1] != s[2] && p[1] != s[7]) || MusicBusy() || CheckedItems(s[5]) <= 0) break;
            m[2] = 1;
            g.pressed = true;
            SelectTick(s);
            return 0;
        case XM_TRANSITION_START:           // B while cdrip.xex comes in: no popup over the page before
            if (s == g.select && p[0] == BACK_FROM) g.pressed = false;
            break;
        case XM_DESTROY:
            if (s != g.select) break;
            KillTimer_(s[1], TIMER);
            g.select = NULL;
            g.wait = 0;
            Drop();
            break;
    }
    return StockSelect(s, m);
}

// ---- the popup ----
// On the left the edition in focus: details_image, 9199's picture of 256 x 256, and its text. Without a cover Now Playing's empty album
// picture in the middle of the same square. On the right:
// Format row: btn_horizontal_spinner_Arrows, a list that shows one value between two arrows. 9199 has it on the Family Timer page (lstTime).
// List: List_LibBrowse: a picture of 64 x 64, a name, a smaller line under it.
// A control asks for its picture's path each time it is drawn, and loads it when it is another one. XUI finds pictures it has by the path:
// one from memory must not have the address and size of an earlier one.
static bool Keep(Picture& to, DWORD size)   // what is in g.room
{
    static DWORD count;
    BYTE* data = (BYTE*)malloc(size + 0x1000);
    if (!data) return false;
    const DWORD at = (DWORD)data + (count++ & 255) * 16;
    memcpy((void*)at, g.room, size);
    WCHAR url[28] = L"memory://", *p = url + 9;
    for (int k = 0; k < 2; k++) {
        for (int shift = 28; shift >= 0; shift -= 4) *p++ = "0123456789ABCDEF"[((k ? size : at) >> shift) & 15];
        if (!k) *p++ = L',';
    }
    *p = 0;
    to.data = data;
    memcpy(to.url, url, sizeof(url));
    return true;
}
static void ShowPicture()                   // the best there is
{
    const WCHAR* url = g.at < 0 ? NULL : g.large.data ? g.large.url : g.editions[g.at].cover.data ? g.editions[g.at].cover.url : NULL;
    const bool any = !g.go && (g.phase == LIST || g.phase == EMPTY);
    if (url) CopyString((WCHAR**)(ClassPart(g.picture, CONTROL_CLASS) + 52), url);          // ImagePath
    SetShow(g.picture, any && url);
    SetShow(g.noPicture, any && !url);
}
static void ShowEdition(DWORD* s)           // all of the selected one: a line in the list is short
{
    WCHAR text[3 * 128 + 4], *p = text, *end = text + 3 * 128 + 3;
    const DWORD i = CurSel(s[6], NULL), h = Child(s[1], L"labelEditPrompt");
    const int at = g.phase == LIST && i < g.editionCount ? (int)i : -1;
    text[0] = 0;
    if (at >= 0) {
        const CdRipEdition& e = g.editions[i].text;
        p = Add(p, end, e.title);
        p = Add(Add(p, end, L"\n"), end, e.artist);
        Add(Add(p, end, L"\n"), end, e.line);
    } else if (!g.go) {
        CdRipEdition* own = g.phase == EMPTY && Open() ? (CdRipEdition*)malloc(sizeof(CdRipEdition)) : NULL;     // the disc's own names, CD-TEXT
        if (own && g.api->GetAlbum(g.rip, own) == S_OK) Add(Add(Add(p, end, own->title), end, L"\n"), end, own->artist);
        else Add(p, end, L"The songs will be named by their number.");
        free(own);
    }
    if (h) SetText_(h, text);
    if (g.phase == LIST) StockCount(s);     // "1 of 9"
    void* old = NULL;
    if (at != g.at) {
        g.at = at;
        g.looked = -1;
        g.rested = GetTickCount();
        old = g.large.data;
        g.large.data = NULL;
    }
    ShowPicture();
    free(old);                              // after nothing leads to it
}
static void ShowLegend()                    // what A does where the focus is
{
    const int text = FocusIn(g.format) ? 35 : 58;       // Select, Rip CD
    if (text == g.legendText) return;
    g.legendText = text;
    SetText_(g.legend, DashText(MusicTexts, text));
}
static void ShowTitle(DWORD* s)
{
    WCHAR head[168];
    Format(head, 168, DashText(MusicTexts, 34), g.editions[0].text.title);
    SetText_(s[2], head);
}
static void Refresh(DWORD* s)               // CUETools' list comes first; MusicBrainz then adds medium, barcode, .. to the same editions. One per turn
{
    static DWORD at;
    if (++at >= g.editionCount) at = 0;
    CdRipEdition now;
    CdRipEdition& shown = g.editions[at].text;
    if (g.api->GetEdition(g.rip, at, &now) != S_OK || !memcmp(&now, &shown, sizeof(now))) return;
    shown = now;                            // the list reads it when it is drawn
    if (!at) ShowTitle(s);
    if ((int)at == g.at) ShowEdition(s);
}
static bool GetEditions()                   // the first ones, or those that a second database has added behind them
{
    const DWORD n = g.state.editions < EDITIONS ? g.state.editions : EDITIONS;
    if (!g.editions) {
        if (!n || !(g.editions = (Edition*)malloc(EDITIONS * sizeof(Edition)))) return false;
        memset(g.editions, 0, EDITIONS * sizeof(Edition));
    }
    for (; g.editionCount < n; g.editionCount++) g.api->GetEdition(g.rip, g.editionCount, &g.editions[g.editionCount].text);
    return true;
}
static void Grow(DWORD* s)                  // they go in before "None"; the focus stays on what it is on
{
    const int none = g.rows - 1, more = (int)g.editionCount - none;
    if (more <= 0) return;
    const bool last = CurSel(s[6], NULL) == (DWORD)none;
    g.rows += more;
    InsertItems(s[6], none, more);
    if (last) SetCurSel(s[6], g.rows - 1);
    ShowEdition(s);                         // "1 of 9"
}
static int PhaseNow()
{
    if (g.phase == LOST) return LOST;
    if (g.broken || Slow()) { g.lost = E_FAIL; return LOST; }
    if (!Poll()) return WAITING;
    if (g.state.status == CDRIP_FAILED || g.number != DISC) { g.lost = Why(); return LOST; }
    // Page 1020 has asked for the details of the first edition already, which can take long: the list is there meanwhile
    const bool known = g.state.status >= CDRIP_CHOOSE_EDITION || (g.state.status == CDRIP_LOOKING_UP && g.state.editions);
    if (known && OtherDisc()) { g.lost = HRESULT_FROM_WIN32(ERROR_MEDIA_CHANGED); return LOST; }
    if (g.go || !known) return WAITING;
    return GetEditions() ? LIST : EMPTY;
}
static void Lay(DWORD* s, int phase)
{
    const bool inList = FocusIn(s[6]) != 0;
    const int old = g.rows;
    g.phase = phase;
    if (phase != LIST) ShowEdition(s);      // lets go of the pictures
    g.rows = 0;
    if (old) DeleteItems(s[6], 0, old);
    if (phase == LOST) {                    // empty under the message: cdrip goes now, with the editions
        g.go = false;
        for (int i = 3; i <= 6; i++) SetShow(s[i], 0);
        SetShow(g.format, 0);
        g.begin = false;
        Release();
        return;
    }
    g.rows = phase == LIST ? g.editionCount + 1 : 1;
    InsertItems(s[6], 0, g.rows);
    SetCurSel(s[6], 0);
    SetShow(s[6], !g.go);
    SetShow(g.format, !g.go);
    SetShow(s[5], phase == WAITING);
    SetShow(s[3], phase == LIST);
    SetShow(s[4], phase == EMPTY);
    if (phase == LIST) ShowTitle(s);
    else if (phase == EMPTY) {
        WCHAR text[256], *p = Add(text, text + 255, DashText(MusicTexts, 37));      // No albums found
        if (g.state.lookup == CDRIP_OFFLINE) Add(Add(p, text + 255, L"\n"), text + 255,
            g.state.error == HRESULT_FROM_WIN32(ERROR_TIME_SKEW) ? kClock : There(CommonText(156)));
        SetText_(s[4], text);
    }
    if (g.shown && !g.go && (inList || (phase != WAITING && !g.touched))) SetFocus_(s[6], 255);        // the result is what A is for now
    ShowEdition(s);
}
static void GetCovers()                     // one of each kind per turn
{
    DWORD size = 0;
    HRESULT r;
    if (!g.room && !(g.room = (BYTE*)malloc(COVER_ROOM))) return;
    if (g.at >= 0 && g.looked != g.at && GetTickCount() - g.rested >= 300) {        // the focus rests: a large one is worth fetching
        r = g.api->GetLargeCover(g.rip, g.at, g.room, COVER_ROOM, &size);
        if (r != E_PENDING) {
            g.looked = g.at;
            if (r == S_OK && size && size <= COVER_ROOM && Keep(g.large, size)) ShowPicture();
        }
    }
    for (DWORD i = 0; i < g.editionCount; i++) {
        Edition& e = g.editions[i];
        if (e.asked) continue;
        r = g.api->GetCover(g.rip, i, g.room, COVER_ROOM, &size);
        if (r == E_PENDING) return;         // in order: another one asked for now would take its place
        e.asked = true;
        if (r == S_OK && size && size <= COVER_ROOM && Keep(e.cover, size) && (int)i == g.at && !g.large.data) ShowPicture();
        return;
    }
}
static int Leave(DWORD* s)
{
    g.leaving = true;
    return NavigateBack(&s[1], 255);
}
static void Proceed(DWORD* s)               // A was pressed
{
    if (!g.sent) {
        if (g.api->ChooseEdition(g.rip, g.choice) != S_OK && g.state.status != CDRIP_READY) return;
        g.sent = true;
        if (!Poll()) return;
    }
    if (g.state.status != CDRIP_READY || !g.select) return;     // the details of the chosen one are on their way
    const bool came = g.choice < 0 || g.state.lookup == CDRIP_FOUND;        // no: the album there is may be the disc's own, CD-TEXT
    if (!came || !ShowNames(g.select)) {
        if (g.choice >= 0) {                // MusicBrainz is busy or gone. Not an album without names instead of the chosen one
            const HRESULT why = g.state.error < 0 ? g.state.error : HRESULT_FROM_WIN32(ERROR_HOST_UNREACHABLE);
            if (g.retried && !ShowError(why)) return;
            g.api->ChooseEdition(g.rip, -1);                    // it only asks again for another one than it has
            g.sent = false;
            if (g.retried) g.go = g.touched = false;            // back to the list
            g.retried = true;
            return;
        }
        NumberNames(g.select);
    }
    BYTE* d = (BYTE*)g.select[9];
    ALBUM_KNOWN(d) = 1;                     // cdrip finds a name of its own
    g.go = false;
    if (OpenScene(s[1], BasePath(s[1]), L"1021_RipProgress.xur", d) < 0 || !g.worker) Leave(s);
}
static void PopupTick(DWORD* s)
{
    if (g.worker || g.leaving) return;
    g.shown = true;
    Serve();
    const int phase = PhaseNow();
    if (phase != g.phase) Lay(s, phase);
    else if (phase == LIST) { Refresh(s); Grow(s); }
    ShowLegend();
    if (phase == LOST) {
        if (ShowError(g.lost)) Leave(s);
        return;
    }
    if (g.go && Open()) Proceed(s);
    else if (phase == LIST) GetCovers();
}
static int PopupInit(DWORD* s, DWORD* m)
{
    static const struct { const WCHAR* name; int at; } kParts[] = {
        { L"labelCDName", 2 }, { L"labelSelectedTrack", 3 }, { L"labelOperation", 4 }, { L"graphic_Loading", 5 },
        { L"listSongs", 6 }, { L"btnDone", 7 }, { L"legend_b", 8 } };
    static const WCHAR* const kFormats[] = { L"Format: WAV", L"Format: FLAC", L"Format: Opus" };
    int i, r;
    m[2] = 1;
    for (i = 0; i < 7; i++) if ((r = ChildByName(s[1], kParts[i].name, &s[kParts[i].at])) < 0) return r;
    g.format = 0;
    g.legend = Child(s[1], L"legend_a");
    BYTE* list = ClassPart(s[6], CONTROL_CLASS);
    BYTE* items = ClassPart(s[6], LIST_CLASS);
    BYTE* page = ClassPart(s[1], SCENE_CLASS);
    if (!list || !items || !page || !g.legend) return E_FAIL;
    g.format = Control(s[1], L"XuiCommonList", L"listFormat", L"btn_horizontal_spinner_Arrows", 445.0f, 12.0f, 420.0f, 47.0f);
    if (!g.format) return E_FAIL;
    CopyString((WCHAR**)(ClassPart(g.format, CONTROL_CLASS) + 32), L"listSongs");
    if ((r = InsertItems(g.format, 0, 3)) < 0) return r;
    for (i = 0; i < 3; i++) SetItemText(g.format, i, kFormats[i]);
    SetCurSel(g.format, g_format);
    // the list
    CopyString((WCHAR**)(list + 8), L"List_LibBrowse");
    CopyString((WCHAR**)(list + 20), L"");                  // Done, hidden here
    CopyString((WCHAR**)(list + 28), L"listFormat");
    *(DWORD*)(items + 244) &= ~1u;                          // Wrap: up from the first one goes to the format
    // the rest
    const DWORD text = Child(s[1], L"labelEditPrompt"), title = Child(s[1], L"labelTitle"), status = Child(s[1], L"labelStatus");
    if (text) Move(text, 13.0f, 283.0f, 420.0f, 172.0f);
    g.at = -1;
    g.picture = Control(s[1], L"XuiControl", L"cover", L"details_image", 13.0f, 15.0f, 256.0f, 256.0f);
    g.noPicture = Control(s[1], L"XuiControl", L"noCover", L"details_image", 93.0f, 95.0f, 96.0f, 96.0f);
    if (!g.picture || !g.noPicture) return E_FAIL;
    CopyString((WCHAR**)(ClassPart(g.noPicture, CONTROL_CLASS) + 52), L"ico_96x_Music.png");
    if (title) SetShow(title, 0);
    if (status) SetShow(status, 0);
    SetShow(s[7], 0);
    Move(s[4], 445.0f, 150.0f, 420.0f, 220.0f);
    Move(s[5], 607.0f, 230.0f, 96.0f, 96.0f);
    WCHAR head[NAME + 40];
    Format(head, NAME + 40, DashText(MusicTexts, 34), g.select ? ALBUM_TITLE((BYTE*)g.select[9]) : L"");
    SetText_(s[2], head);
    g.shown = g.touched = g.leaving = g.go = false;
    g.legendText = 0;
    g.rows = 0;
    g.phase = WAITING;
    g.popup = s;
    if (g.stage != OPEN) { g.began = GetTickCount(); g.begin = true; }      // it was unloaded: another disc, or an error
    Serve();
    const int phase = PhaseNow();
    Lay(s, phase == LOST ? WAITING : phase);                // the first turn of the timer says what is wrong
    CopyString((WCHAR**)(page + 4), phase == WAITING ? L"listFormat" : L"listSongs");       // DefaultFocus
    return SetTimer_(s[1], TIMER, 100);
}
static int PopupProc(DWORD* s, DWORD* m)
{
    const DWORD* p = (const DWORD*)m[4];
    switch (m[1]) {
        case XM_NOTIFY:
            if (p[0] == NOTIFY_SELCHANGED) {
                if (p[1] == s[6]) ShowEdition(s);
                else if (p[1] == g.format) g.touched = true;
            }
            if (p[0] != NOTIFY_PRESS || g.leaving) return 0;
            m[2] = 1;
            if (p[1] == s[8]) return Leave(s);
            if (g.go || g.phase == LOST) return 0;
            if (p[1] == g.format) SetFocus_(s[6], 255);
            else if (p[1] == s[6]) {
                const DWORD i = CurSel(s[6], NULL);
                g.choice = g.phase == LIST && i < g.editionCount ? (LONG)i : -1;
                g_format = CurSel(g.format, NULL);
                g.go = true;
                g.retried = false;
                Lay(s, WAITING);
            }
            return 0;
        case XM_TIMER:
            m[2] = 1;
            if (p[0] == TIMER) PopupTick(s);
            return 0;
        case XM_DESTROY:
            KillTimer_(s[1], TIMER);
            g.popup = NULL;
            g.go = false;
            free(g.large.data);             // it has faded out
            g.large.data = NULL;
            g.sent = false;
            Drop();
            return 0;
        case XM_TRANSITION_START:           // also when Now Playing closes all pages, because the disc is out: nothing to say then
            if (p[0] == BACK_FROM) g.leaving = true;
            return 0;
        case XM_NAV_RETURN: return 0;
    }
    return StockProgress(s, m);
}
static int ListProc(DWORD* list, DWORD* m)  // the list of 1021 asks for what it draws
{
    if (!g.popup || (DWORD*)list[2] != g.popup) return StockList(list, m);
    DWORD* p = (DWORD*)m[4];
    const DWORD i = p ? p[0] : 0;
    const DWORD editions = g.phase == LIST && g.rows ? g.rows - 1 : 0;      // rows with one
    const Edition* e = i < editions ? &g.editions[i] : NULL;
    // p[2] 0: for the list itself, not for a row. List_LibBrowse has a text of its own where "1 of 9" is
    if ((m[1] == XM_GET_TEXT || m[1] == XM_GET_IMAGE) && !p[2]) { p[m[1] == XM_GET_TEXT ? 3 : 4] = 0; m[2] = 1; return 0; }
    switch (m[1]) {
        case XM_GET_ITEMCOUNT:
            if (i) return 0;                // another question
            p[1] = g.rows;
            break;
        case XM_GET_TEXT:                   // item, which text, -, the text
            p[3] = e ? (p[1] == 0 ? (DWORD)e->text.title : p[1] == 1 ? (DWORD)e->text.line : 0) :
                i + 1 == (DWORD)g.rows && !p[1] ? (DWORD)(editions ? GamerText(22) : DashText(MusicTexts, 58)) : 0;
            break;
        case XM_GET_IMAGE:                  // item, which picture, -, -, its path
            p[4] = e && !p[1] && e->cover.data ? (DWORD)e->cover.url : 0;
            break;
        default: return StockList(list, m);
    }
    m[2] = 1;
    return 0;
}

// ---- the page 1021 while it rips ----
// The object the page asks: 11 {state, size, done, -} for each song, 12 their number, 14 not 0: xam is still making the files, which
// also turns "edit this song" off. States: 0 waiting, 1 at work, 2 done, 3 failed.
static DWORD WINAPI StartThread(LPVOID turn)
{
    // The page may have gone before the lock comes, and its unlocking with it. The next rip's lock waits until this one has been taken back
    EnterCriticalSection(&g_player);
    LockPlayer(0);
    const bool gone = g.turn != (LONG)turn;
    if (gone) UnlockPlayer(0);
    else {
        g_host->Link();
        WriteFormat();                      // a disk that has to spin up takes seconds: a later rip must not have written its turn before this
        g.locked = (LONG)turn;
    }
    LeaveCriticalSection(&g_player);
    return 0;
}
static int WorkerHook(DWORD* w, BYTE* disc)
{
    if (!Open() || g.state.status != CDRIP_READY || g.worker) return StockWorker(w, disc);
    DWORD n = CHOSEN_COUNT(disc);
    DWORD* songs = (DWORD*)DashAlloc(16 * n);
    if (!songs) return E_OUTOFMEMORY;
    memset(songs, 0, 16 * n);
    w[0] = (DWORD)disc;
    InterlockedIncrement((volatile LONG*)(disc + 100396));      // its owner lets go of it
    w[11] = (DWORD)songs;
    w[12] = n;
    w[14] = 1;
    g.worker = w;
    g.disc = disc;
    g.percent = ~0u;
    g.started = g.finished = g.reading = false;
    g.refused = S_OK;
    const LPVOID turn = (LPVOID)InterlockedIncrement(&g.turn);
    if (!Thread(StartThread, turn)) StartThread(turn);
    return 0;
}
static HRESULT StartChosen()                // Start: 64 songs at most, or all with ~0: only some of those behind show as failed
{
    ULONGLONG mask = 0, behind = 0;
    const bool more = (g.api->flags & CDRIP_MORE) != 0;
    g.wanted = 0;
    for (DWORD k = 0; k < CHOSEN_COUNT(g.disc); k++) {
        DWORD i = (CHOSEN(g.disc)[k] - SONG(g.disc, 0)) / 984;
        if (i < 64) mask |= 1ull << i;
        else if (more) behind |= 1ull << (i - 64);
        else continue;
        g.wanted++;
    }
    g.whole = !more && mask == ~0ull;
    return more ? g.api->StartMore(g.rip, ROOT, (CdRipFormat)g_format, mask, behind) : g.api->Start(g.rip, ROOT, (CdRipFormat)g_format, mask);
}
static int ProgressHook(DWORD* s)           // the page's timer, every 300 ms
{
    if (!g.worker || (DWORD*)s[10] != g.worker || g.finished) return StockTick(s);
    if (!Poll()) return 0;
    if (!g.started) {
        if (g.locked != g.turn) return 0;
        HRESULT r = StartChosen();
        g.started = true;
        g.refused = r;
        if (r >= 0 && !Poll()) return 0;
    }
    if (g.refused < 0) { g.state.status = CDRIP_FAILED; g.state.error = g.refused; }        // every time: it may have to wait for the Guide
    if (g.state.status < CDRIP_RIPPING) return 0;
    if (!g.reading && g.state.status == CDRIP_RIPPING) {
        if (g.number != DISC) {             // taken out, maybe for another one: nothing has been read, so cdrip can't know
            g.api->Cancel(g.rip);
            g.refused = HRESULT_FROM_WIN32(ERROR_MEDIA_CHANGED);
            g.state.status = CDRIP_FAILED;
            g.state.error = g.refused;
        } else if (g.state.track) {
            g.reading = true;
            if (g.select) ShowNames(g.select, true);        // MusicBrainz may have come only now: the names the files get
        }
    }
    const bool over = g.state.status > CDRIP_RIPPING;
    if (g.state.done) g.wrote = true;
    if (g.state.status == CDRIP_FAILED && !ShowError(Why())) return 0;      // the Guide is open: when it is closed
    DWORD* song = (DWORD*)g.worker[11];
    for (DWORD k = 0; k < g.worker[12]; k++, song += 4) {   // cdrip goes through them in the same order
        const DWORD index = (CHOSEN(g.disc)[k] - SONG(g.disc, 0)) / 984;
        song[1] = 100;
        song[2] = 0;
        if (g.api->flags & CDRIP_GOES_ON) {
            CdRipSong now = { CDRIP_SONG_WAITING, 0 };
            g.api->GetSong(g.rip, index, &now);
            song[0] = over && now.status < CDRIP_SONG_DONE ? CDRIP_SONG_FAILED : now.status;
            if (song[0] == CDRIP_SONG_WORKING) song[2] = now.percent < 100 ? now.percent : 99;
            continue;
        }
        const DWORD at = g.whole ? index : k;               // without it: all before the one at work are done
        const bool never = !g.whole && k >= g.wanted;
        song[0] = never ? 3 : at < g.state.done || g.state.status == CDRIP_DONE ? 2 : over ? 3 : 0;
        if (!over && g.reading && at == g.state.done && !never) { song[0] = 1; song[2] = g.state.trackPercent < 100 ? g.state.trackPercent : 99; }
    }
    if (!over && g.reading && g.percent != g.state.discPercent) {       // "Ripping CD: 45%". Before that the page's own "Ripping CD"
        WCHAR number[8], text[64];
        g.percent = g.state.discPercent;
        Add(AddNumber(number, number + 7, g.percent), number + 7, L"%");
        Format(text, 64, DashText(MusicTexts, 33), number);
        SetText_(s[4], text);
    }
    g.finished = over;
    if (over) Finish();                     // the last page only shows what has been done
    return over ? StockTick(s) : 0;         // it looks whether all songs are done or failed: they may be since Poll()
}
static int DropHook(DWORD* w)               // Done, B and Yes, or the page goes
{
    if (w == g.worker) {
        if (Open()) {
            if (g.api->GetState(g.rip, &g.state) >= 0 && g.state.done) g.wrote = true;
            g.api->Cancel(g.rip);
        }
        w[12] = w[14] = 0;                  // nothing of xam's to undo
        g.worker = NULL;
        g.disc = NULL;
        InterlockedIncrement(&g.turn);
        Finish();
    }
    return StockDrop(w);
}
static int ProgressProc(DWORD* s, DWORD* m)
{
    if (m[1] == XM_INIT && *(void**)m[4] == &g) return PopupInit(s, m);
    if (s == g.popup) return PopupProc(s, m);
    int r = StockProgress(s, m);
    if (m[1] == XM_INIT && g.worker && (DWORD*)s[10] == g.worker) {
        const DWORD h = Child(s[1], L"labelEditPrompt");         // "You can edit song information"
        if (h) SetShow(h, 0);
    }
    return r;
}

// ---- into the dash ----
struct Word { DWORD at, original; void* to; int thunk; };    // thunk + 1: a call, it goes through the plugin
static const Word kWords[] = {
    { SELECT_AT, 0, (void*)SelectProc, 0 },                     // the message functions in the tables of RipCDSelectScene (the plugin's until now),
    { 0x9201BA4C, 0x92236428, (void*)ProgressProc, 0 },     // RipCDProgressScene
    { 0x9201BA54, 0x92235850, (void*)ListProc, 0 },         // and RipCDProgressList
    { 0x9223602C, 0x4BFFFA15, NULL, 1 },              // 1021 makes its ripping object
    { 0x922363D4, 0x4BFFF1CD, NULL, 2 },              // its timer
    { 0x92235964, 0x4BFFFDCD, NULL, 3 },          // it lets go of the object: the page is destroyed,
    { 0x922359D4, 0x4BFFFD5D, NULL, 3 },          // or left
};
#define WORDS (sizeof(kWords) / sizeof(kWords[0]))

extern "C" const RipPages* RipCdPages(const RipHost* host)      // on the dash's UI thread
{
    static const RipPages pages = { SelectProc, WorkerHook, ProgressHook, DropHook };
    int i;
    if (host->version != RIPCD_VERSION) return NULL;
    for (i = 0; i < WORDS; i++) if (kWords[i].original && *(const DWORD*)kWords[i].at != kWords[i].original) return NULL;
    g_host = host;
    InitializeCriticalSection(&g_player);
    for (i = 0; i < WORDS; i++) {
        const Word& w = kWords[i];
        host->Put(w.at, w.thunk ? 0x48000001 | ((host->Thunk[w.thunk - 1] - w.at) & 0x03FFFFFC) : (DWORD)w.to);
    }
    return &pages;
}
BOOL APIENTRY DllMain(HANDLE, DWORD, LPVOID) { return TRUE; }
