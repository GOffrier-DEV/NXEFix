// The 9199 dash's calls into xam that 17559 no longer has or that changed. Included by dashftp.cpp; DASH_CALLS go into kCalls.
// The kernel lets a missing call through as "do nothing": it returns with r3 as it was, the first argument. xam 9199 addresses in brackets.
#include <string.h>
#include "../music.h"                    // XamPut

#define WELCOME 0x4E584538             // first word of its request for the welcome page; the same in guide_pages.inl
const char* OldLocale();                // 974, pages/host.inl. The dash: pictures of a game for a country or language it doesn't know
bool GuideReady();                      // this and the next: pages/dashlink.inl
int DashMessenger(DWORD user, DWORD conversation);
int DashMessengerSignIn(DWORD user, DWORD on);
int DashPasswordSaved(DWORD user, DWORD* on);
int DashSavePassword(DWORD user, DWORD on);
int DashSaveLiveId(DWORD user, const WCHAR* mail, const WCHAR* password, void* overlapped);
int DashServiceCall(DWORD app, DWORD message, void* data, void* more);
int DashServiceStart(DWORD app, DWORD message, DWORD* overlapped, void* data, DWORD size);
int DashPartyInvite(DWORD user, const ULONGLONG* xuids, DWORD count, const WCHAR* text);

struct KNAME { USHORT len, max; const char* buf; };
struct KOBJECT { HANDLE root; KNAME* name; ULONG attributes; };
extern "C" {
    void RtlInitAnsiString(KNAME*, const char*);
    LONG NtQueryFullAttributesFile(KOBJECT*, void* information);
    LONG ExGetXConfigSetting(WORD category, WORD setting, void* to, WORD room, WORD* size);
}

// ---- 9199's own system update packages, as Microsoft made them, in HDD:\NXEfix ----
// 17559 has other ones, so the dash finds no livepack.xex (its Friends channel, video chat, themes), no first run video and no
// membership pictures. It asks xam which package a file is in and opens that one: for those files it is one of these, if it is there.
#define UPDATE(n) "\\Device\\Harddisk0\\Partition1\\NXEfix\\FFFE07DF0000000" n
static int FindPackageHook(const char* name, char* path, DWORD room, DWORD* flags)      // 1600
{
    int r = ((int (*)(const char*, char*, DWORD, DWORD*))0x816E8D40)(name, path, room, flags);
    if (r >= 0 || !name || !path) return r;
    const char* package = !_stricmp(name, "livepack.xex") ? UPDATE("6") : !_stricmp(name, "MigrationVideo.wmv") ? UPDATE("7") :
        !_strnicmp(name, "crown", 5) || !_strnicmp(name, "milestone", 9) ? UPDATE("1") : NULL;
    if (!package || strlen(package) >= room) return r;
    KNAME file;
    KOBJECT object = { NULL, &file, 0x40 };                 // OBJ_CASE_INSENSITIVE
    __declspec(align(8)) BYTE information[56];
    RtlInitAnsiString(&file, package);
    LONG there = NtQueryFullAttributesFile(&object, information);
    LogNotify(0xE6000000, there, *(const DWORD*)name);
    if (there < 0) return r;
    strcpy(path, package);
    return 0;
}
// livepack.xex 2.0.9199 calls the Messenger service through import stubs of its own (9F86B420, the same code as 92468D28 in the dash):
// they get the dash's answers. The kernel made the stubs into lis, addi, mtctr, bctr
static void LivePackCall(DWORD site, DWORD call, DWORD stub, void* to)
{
    const DWORD* s = (const DWORD*)stub;
    if (!MmIsAddressValid((void*)site) || !MmIsAddressValid((void*)stub) || *(const DWORD*)site != call ||
        s[2] != 0x7D6903A6 || s[3] != 0x4E800420) { LogNotify(0xE6000004, site, 0); return; }
    XamJump(stub, to);
}
static int g_dashStarts;                                    // 9199 dashes since power-on
static DWORD g_dashThread;                                  // its UI thread
static int LivePackHook()                                   // 921446A0, once while the dash starts
{
    g_dashThread = GetCurrentThreadId();
    PackagesBegin();                                        // the first list that needs them is asked for 0.25 s later
    int r = ((int (*)())0x921446A0)();
    if (*(volatile DWORD*)0x92801730) {
        LivePackCall(0x9F86B464, 0x480B1DF1, 0x9F91D254, (void*)DashServiceCall);
        LivePackCall(0x9F86B480, 0x480B1605, 0x9F91CA84, (void*)DashServiceStart);
    }
    LogNotify(0xE6000001, *(volatile DWORD*)0x92801730, r); // its module, 0: not loaded
    return r;
}

// ---- first run ----
// 2001 (81932230), asked each time the home page is made: does the welcome to the new dashboard have to be shown? As a missing call it
// said yes to every start and to every command from the Guide: the dash dropped the command, turned the Guide off (context 7) and
// started its page again with "play the video" (54). 9199 says yes for a console that last ran 2.0.7199 or older. Here only if
// its video is there too: the video's end is what writes the version down, without it the welcome would come back every time.
static BOOL FirstRunHook()
{
    DWORD last = 0, mode = 0;
    WORD size = 0;
    char path[260];
    BOOL run = ExGetXConfigSetting(10, 2, &last, 4, &size) >= 0 && last - 1 <= 0x201C1FFE &&
        ((int (*)(DWORD*))0x816E9AC0)(&mode) >= 0 && (mode & 2) && FindPackageHook("MigrationVideo.wmv", path, sizeof(path), &mode) >= 0;
    LogNotify(0xE6000002, last, run);
    return run;
}
static int WelcomeHook(XOVERLAPPED* overlapped)             // 2008 (81916A38): page 8 of 9199's hud.xex, see OpenHud
{
    if (!GuideReady()) return -1;                           // the dash goes on without it (922ECF84)
    DWORD p[4] = { WELCOME, 255, 8, (DWORD)overlapped };
    if (!((int (*)(int))0x816CAC60)(1)) return 5;
    int r = ((int (*)(DWORD, DWORD, XOVERLAPPED*, void*, DWORD))0x816A2F80)(0xFE, 0x21014, overlapped, p, sizeof(p));
    return ((int (*)(int, DWORD))0x816C16C8)(r, 997);
}

// ---- changed ----
// 1605 got a third argument, a second result. The dash's r5 is whatever was in it: 17559 writes there
static int ExtendedPartitionHook(DWORD device, DWORD* has)
{
    DWORD size;
    return ((int (*)(DWORD, DWORD*, DWORD*))0x816E8DF8)(device, has, &size);
}
// 487, 488: 9199 passes the user first
static int DashTime(DWORD, ULONGLONG time, WCHAR* to, DWORD room) { return ((int (*)(ULONGLONG, WCHAR*, DWORD))0x816BF0E8)(time, to, room); }
static int DashDate(DWORD, ULONGLONG time, WCHAR* to, DWORD room) { return ((int (*)(ULONGLONG, WCHAR*, DWORD))0x816BED50)(time, to, room); }
// "Customize Avatar" (922E8F98) looks for 9199's package of the editor. 17559 has a call that starts its own
static int AvatarHook()
{
    int r = ((int (*)())0x922E8F98)();
    return r < 0 ? ((int (*)(DWORD, DWORD, const WCHAR*))0x816E2ED0)(((DWORD (*)())0x921F7260)(), 0, NULL) : r;
}

// A disc went in and is played at once (921F68C0): the dash has xam start "what is in the drive" (flags 12). For a music CD that is a dash
// again, and 17559's xam takes its own. What the dash's tray tile does with a music CD instead: Now Playing, without a new start.
// A film: a new dash as in 9199, ours, with the order to play it. 9199's player is all in dash.xex and calls nothing of xam or the kernel that
// 17559 lacks or changed. If FilmEnd isn't in place this is another dash than the one it was written for, and 17559's own plays the film
#define FILMS (*(const DWORD*)0x92315EFC != 0x4842B369)
// The film is over, stopped, or out of the drive (92315E38): the player empties the launch data and has xam start "the dash". 17559 marks what a
// dash hands over as a command (10000000, 8169E2C8), and with a command it could be the one in flash
static int FilmEnd(const char*, const char*, const char*, DWORD flags)
{
    char full[340];
    bool ours = GuideDashFull(full);
    if (!ours) { GuideDashPath(); ours = GuideDashFull(full); }     // a film right after power-on: there was no home page yet
    LogNotify(0xE600000B, ours, GetTickCount());
    return ((int (*)(const char*, const char*, const char*, DWORD))0x816A0D70)(ours ? full : NULL, NULL, NULL, flags);
}
static int DiscHook(DWORD a, DWORD b, DWORD c, DWORD flags, DWORD e)
{
    DWORD media = 0;
    if (flags == 0x12) ((void (*)(DWORD*, DWORD*))0x8169CF20)(&media, NULL);            // XamLoaderGetMediaInfo
    char full[1020];
    if (media == 5 && FILMS && GuideDiscOrder(5, full)) {
        LogNotify(0xE600000A, 0, GetTickCount());
        return ((int (*)(const char*, DWORD, DWORD, DWORD, DWORD))0x921F66D8)(full, 0, 0, 0x10, e);     // fades out, then xam
    }
    if (media != 7) return ((int (*)(DWORD, DWORD, DWORD, DWORD, DWORD))0x921F66D8)(a, b, c, flags, e);
    // While a video plays full screen, another thread looks after the disc (92141980). It can't open pages; the UI thread hears of the
    // disc too, after the video
    if (g_dashThread && GetCurrentThreadId() != g_dashThread) return 0;
    // The tile only works on the home page: with the music pages open already (the box "The disc was removed" over them) the class of the
    // first one is in use, 9222D7A0 can't register it again and goes home. Then as the new dash of 9199 begins: its command 6, the
    // music, with 1 for "play the CD" (9222D988). It closes all pages first
    const DWORD* page = ((const DWORD* (*)(const WCHAR*))0x9217FA70)(L"MediaSourceSelectionScene");     // 13: how many there are
    const bool open = page && page[13];
    LogNotify(0xE6000005, open, 0);
    static const DWORD play = 0x01000000;
    if (open) ((int (*)(DWORD, const void*, DWORD))0x921F74D8)(6, &play, sizeof(play));
    else ((void (*)())0x922E15A8)();                        // TraySlot_Activate
    return 0;
}

// Console switched on with a music CD in the tray, "start the disc" set: xam starts the dash with the order to play it, launch data with command 6 and
// a 1 (8169F680; 9199's 818FB26C). Whether that comes along when another program starts our dash in place of xam's isn't known. If it hasn't, it is
// given here, where the dash looks at it for the first time that matters to command 6: its first page opens (921433E8). Without a CD nothing changes,
// nor when a game or another program was there first: then nobody has just switched the console on. A film is over before any page opens, if its
// order came along; if not, it takes a new start of the dash
static int FirstPageHook(DWORD a, DWORD b, DWORD c)
{
    DWORD* order = (DWORD*)0x92800F80;                      // the launch data
    if (g_dashStarts == 1 && GetTickCount() < 120000) {         // the plugin outlives the dash: once per power-on
        DWORD flags = 0;
        DWORD media = (*(const DWORD**)0x81A9F850)[168];    // the title before this one, 0 for the first since power-on: xam's own test (816AECF0). Or a dash: seen on the console
        WORD size;
        // As 8169D448: 2000 the disc, 800 and 20000 IPTV and Media Center instead; 36: switched on with the remote's Media Center button
        if (!order[1] && (!media || media == 0xFFFE07D1) && ExGetXConfigSetting(3, 12, &flags, 4, &size) >= 0 && (flags & 0x22840) == 0x2040 && *(BYTE*)0x81AA0B09 != 36)
            ((void (*)(DWORD*, DWORD*))0x8169CF20)(&media, NULL);
        LogNotify(0xE6000009, order[1], media);             // the order that came along; what is in the drive, or the title before
        if (media == 7) { order[1] = 6; order[2] = 255; ((BYTE*)order)[12] = 1; }
        g_dashStarts = 2;
        char full[1020];
        if (media == 5 && FILMS && GuideDiscOrder(5, full)) {
            LogNotify(0xE600000A, 1, GetTickCount());
            ((int (*)(const char*, const char*, const char*, DWORD))0x816A0D70)(full, NULL, NULL, 0x10);
        }
    }
    return ((int (*)(DWORD, DWORD, DWORD))0x921433E8)(a, b, c);
}

#define DASH_CALLS \
    { 0x921436A8, 0x4BFFFD41, (void*)FirstPageHook }, \
    { 0x921FEB28, 0x4854281D, (void*)OldLocale }, \
    { 0x921F691C, 0x4BFFFDBD, (void*)DiscHook }, { 0x92315EFC, 0x4842B369, (void*)FilmEnd }, \
    { 0x921421A4, 0x480024FD, (void*)LivePackHook }, \
    { 0x92143F54, 0x485FD011, (void*)FindPackageHook }, { 0x921446C8, 0x485FC89D, (void*)FindPackageHook }, \
    { 0x922E7D98, 0x484591CD, (void*)FindPackageHook }, { 0x922E8BFC, 0x48458369, (void*)FindPackageHook }, \
    { 0x922ECD98, 0x484541CD, (void*)FindPackageHook }, { 0x922FF8C4, 0x484416A1, (void*)FindPackageHook }, \
    { 0x92143018, 0x485FDEAD, (void*)FirstRunHook }, { 0x922ECB4C, 0x48454378, (void*)FirstRunHook }, \
    { 0x922ECF38, 0x48454AFD, (void*)WelcomeHook }, \
    { 0x92201888, 0x4853FB3D, (void*)ExtendedPartitionHook }, { 0x922AA6BC, 0x48496D09, (void*)ExtendedPartitionHook }, \
    { 0x922ADF58, 0x4849346D, (void*)ExtendedPartitionHook }, { 0x922AE240, 0x48493185, (void*)ExtendedPartitionHook }, \
    { 0x9221AD20, 0x48526815, (void*)DashTime }, { 0x9221B0C8, 0x4852646D, (void*)DashTime }, \
    { 0x9221DABC, 0x48523A79, (void*)DashTime }, { 0x922B23C4, 0x4848F171, (void*)DashTime }, \
    { 0x9221ACEC, 0x48526859, (void*)DashDate }, { 0x9221DAA8, 0x48523A9D, (void*)DashDate }, \
    { 0x922620C4, 0x484DF481, (void*)DashDate }, { 0x92262110, 0x484DF435, (void*)DashDate }, \
    { 0x922B23A8, 0x4848F19D, (void*)DashDate }, { 0x922E7230, 0x4845A315, (void*)DashDate }, \
    { 0x922EE728, 0x48452E1D, (void*)DashDate }, \
    { 0x922E9188, 0x4BFFFE11, (void*)AvatarHook }, \
    { 0x92264484, 0x484DD271, (void*)DashMessenger }, \
    { 0x92266AB0, 0x484DAC75, (void*)DashMessengerSignIn }, \
    { 0x92263F64, 0x484DD781, (void*)DashPasswordSaved }, { 0x922665D8, 0x484DB10D, (void*)DashPasswordSaved }, \
    { 0x92266AD0, 0x484DAC45, (void*)DashSavePassword }, { 0x922F4BD4, 0x4844CB41, (void*)DashSavePassword }, \
    { 0x92266B08, 0x484DABFD, (void*)DashSaveLiveId }, { 0x922F4914, 0x4844CDF1, (void*)DashSaveLiveId }, \
    { 0x92468D6C, 0x482D8409, (void*)DashServiceCall }, \
    { 0x92468D88, 0x482D83DD, (void*)DashServiceStart }, \
    { 0x92202A6C, 0x4853E9E9, (void*)DashPartyInvite },
