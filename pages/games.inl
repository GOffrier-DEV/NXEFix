// The Guide and the pages while a game is running. Included by guide.cpp behind kPages.
// The switch is the line InGames=1 in HDD:\NXEfix\nxefix.ini, read once per power-on (GuideStart). Without it 17559's
// Guide opens in games and nothing in here does anything. g_memory.inGames is the setting (pages/memory.inl).

// ---- is there room ----
// The game can't take the system's memory, but what xam does for a game (voice, party, music, downloads) comes from the same pool.
// Pages of 4 KB: the program, and every picture in its file as a texture (32 aligned, 4 bytes a pixel). Nothing shows all of
// them at once, so this is more than is ever used: opening the Guide takes 335 pages on the console, skin included. Without the
// Guide's largest one, 52 pages: only the page that offers Xbox LIVE has it, and SPARE is enough for that.
static const struct { const char* file; WORD program, pictures; } kSizes[] = {
    { "guide", 96, 53 },
    { "friends", 153, 255 }, { "quickchat", 70, 98 }, { "voicemail", 59, 27 }, { "feedback", 53, 24 }, { "gamerprofile", 74, 34 },
    { "signin", 40, 0 }, { "createprofile", 32, 57 }, { "deviceselector", 15, 20 }, { "vk", 32, 16 }, { "minimediaplayer", 33, 11 },
    { "marketplace", 176, 46 },
};
#define SKIN_PROGRAM  56
#define SKIN_PICTURES 132
#define ANY_PAGE      787                   // one that isn't in the list: avatarminicreator, 123 and 664
#define SPARE         128                   // left over for: the keyboard on top (48), gamer pictures (4 each), glyphs, a pop-up
#define ONE_PIECE     0x40000               // the largest picture needs 208 KB in one piece
#define XUI_FREE      0x80000               // heap 4. All scenes of skin and Guide are 120 KB as files, four times that as objects
#define XAM_FREE      0x20000               // heap 1: lists and messages

static bool Enough(const Page* page)
{
    if (DashRunning()) return true;         // as it was
    DWORD need = ANY_PAGE;
    for (int i = 0; i < COUNT(kSizes); i++) if (!strcmp(kSizes[i].file, page->file)) need = kSizes[i].program + kSizes[i].pictures;
    need += SKIN_PICTURES + SPARE;
    if (!g_skinModule) need += SKIN_PROGRAM;
    g_memory.page = page - kPages;
    const MemoryNote& n = Note(0xE9000051, g_memory.page);
    DWORD why = 0;
    if (n.pool < need) why |= 1;
    if (n.xui < XUI_FREE) why |= 2;
    if (n.xam < XAM_FREE) why |= 4;
    if (!why) {                             // textures are contiguous
        void* p = MmAllocatePhysicalMemoryEx(2, ONE_PIECE, PAGE_READWRITE, 0, 0xFFFFFFFF, 0x1000);
        if (p) MmFreePhysicalMemory(2, p); else why = 8;
    }
    LogNotify(0xE9000051, need, n.pool);
    if (why) { Note(0xE9000052, why << 16 | need); LogNotify(0xE9000052, why, page - kPages); }       // 17559's opens
    return !why;
}
static bool Allowed()                       // for pop-ups too
{
    if (DashRunning()) return true;
    if (!g_memory.inGames) return false;
    DWORD s[26] = { sizeof(s) };
    return MmQueryStatistics(s) >= 0 && s[14] >= SPARE;
}

// ---- to the dash ----
// Xbox Dashboard, Library, Settings, Family, Account Management: the command goes into the launch data and xam is asked for
// "the dash" (hud.xex 9199 913EA904 and all pages; 17559's own 816A13FC). With a command DashLaunch leaves that as the one in
// flash. So the 9199 dash is started by its path; launch data survives that as it does for any title.
struct KString { USHORT length, room; const char* text; };
extern "C" {
    extern char* ExLoadedImageName;         // the running title's file, a \Device path
    void RtlInitAnsiString(KString*, const char*);
    LONG ObCreateSymbolicLink(KString*, KString*);
    LONG ObDeleteSymbolicLink(KString*);
}
static char g_dash[80], g_dashFolder[260];  // PrsmD:\dash.xex, what PrsmD: stands for
void GuideDashPath()                        // from dashftp.cpp when the 9199 dash has its home page up
{
    const char* name = ExLoadedImageName;
    g_dash[0] = 0;
    if (!MmIsAddressValid((void*)name) || strncmp(name, "\\Device\\", 8) || !strncmp(name, "\\Device\\Flash", 13)) return;
    const char* file = strrchr(name, '\\') + 1;
    if (file - name >= sizeof(g_dashFolder) || strlen(file) >= sizeof(g_dash) - 8) return;
    memcpy(g_dashFolder, name, file - name - 1);
    g_dashFolder[file - name - 1] = 0;
    strcat(strcpy(g_dash, "PrsmD:\\"), file);
    LogNotify(0xE9000053, 0, g_memory.inGames);
}
// On the Guide's thread, a system one: the kernel takes every object a title's thread made out of the whole name space when the
// title ends (8008A818), also out of \System??. xam turns the path into a \Device one during the call (816A0FD4).
static bool DashLink()
{
    KString link, target;
    RtlInitAnsiString(&target, g_dashFolder);
    RtlInitAnsiString(&link, "\\System??\\PrsmD:");
    ObDeleteSymbolicLink(&link);
    LONG r = ObCreateSymbolicLink(&link, &target);
    LogNotify(0xE9000054, r, 0);
    return r >= 0;
}
static __forceinline bool DashKnown()       // a film right after power-on plays before the dash has a home page
{
    if (!g_dash[0] && DashRunning()) GuideDashPath();
    return g_dash[0] != 0;
}
static LONG LaunchForCd(const char*, const char*, const char*, DWORD flags);
static LONG LaunchTitle(const char* path, const char* mount, const char* arguments, DWORD flags)
{
    if (!path && (flags & 2)) return LaunchForCd(NULL, NULL, NULL, flags);      // the disc in Quick Launch (913F828C)
    // 2: whatever is in the drive; 1000: the right trigger is held, xam's way to the dash in flash
    // The dash gets its commands as a message, but not while it plays a film (context 5): then it is started again with them (913EA898, 816A1330)
    const bool dash = DashRunning();
    if (!path && !(flags & 0x1002) && (dash ? ((DWORD (*)())0x816E16E0)() == 5 : g_memory.inGames != 0) && DashKnown() &&
        ((int (*)())0x81A721C4)() == 2 && DashLink()) path = g_dash;
    return ((LONG (*)(const char*, const char*, const char*, DWORD))0x816A0D70)(path, mount, arguments, flags);
}

bool GuideDashFull(char* to)                 // its \Device path, without a drive: a title's threads have other links than the Guide's. 340 characters
{
    if (!g_dash[0]) return false;
    strcat(strcpy(to, g_dashFolder), g_dash + 6);                   // behind "PrsmD:"
    return true;
}
// A film or a music CD is played by a new dash: xam starts one with command 7 or 6 (8169F680), its own. The same order for ours. A dash reads it
// at 921401F0 and plays a film before it has any page (92142C44). All of the player is in dash.xex: no other file is needed
static volatile char g_films;               // '0', the line Films=0: 17559's dash plays films; 0: the settings haven't been read yet
bool GuideDiscOrder(DWORD media, char* full)
{
    if (media == 5) {
        for (int i = 0; i < 200 && !g_films; i++) Sleep(10);    // only a film in the drive at power-on can be that early
        if (g_films != '1') return false;
    }
    if (!DashKnown()) return false;
    memset(full, 0, 1020);
    ((DWORD*)full)[1] = media == 5 ? 7 : 6;
    ((DWORD*)full)[2] = 255;
    full[12] = media == 7;
    ((int (*)(const void*, DWORD))0x8169F4A8)(full, 1020);      // XamLoaderSetLaunchData
    return GuideDashFull(full);
}
// xam 816C8E88, event 7 of the kernel's video part (800F01F4, VdpEDIDDiscovery): another screen was plugged in. A dash starts again (flags 10),
// from a game what is in the drive (12): a game or a film, or else the dash, for a music CD with the order to play it (8169F680, 9199's 818FB26C:
// command 6 with a 1, for a film 7). With a path xam neither gives that order nor takes the launch data of the game away, so both are done here. A disc
// that is put in during a game starts nothing, in 9199 neither. The event comes when the screen's EDID is another one than the last, in the first three
// minutes only (800F00E8, 800F0184): the same screen off and on is none, so it can't go round in circles
static LONG LaunchForCd(const char*, const char*, const char*, DWORD flags)        // always NULL, NULL, NULL
{
    char full[1020];                        // of launch data, then the path
    const char* path = NULL;
    DWORD media = 0;
    const bool game = (flags & 2) != 0;
    if (game && ((int (*)())0x816E3510)()) ((void (*)(DWORD*, DWORD*))0x8169CF20)(&media, NULL);     // the console has been set up: until then xam starts the dash only (8169D448); XamLoaderGetMediaInfo
    const bool disc = media == 7 || media == 5;
    if ((flags & 0x10) && media != 1 && media != 2 && (disc ? GuideDiscOrder(media, full) : GuideDashFull(full))) {
        flags = game && !disc ? 0x20010 : 0x10;     // 20000: no launch data
        path = full;
        LogNotify(0xE9000055, media, flags);
    }
    return ((LONG (*)(const char*, const char*, const char*, DWORD))0x816A0D70)(path, NULL, NULL, flags);
}

// In xam itself, at the end of 627 (816F00C8) and 660 (816F00E8), so for 17559's Guide too: it opens in a game without room for ours, and its Quick
// Launch (913F71EC) shows the same packages. 627 starts everything that isn't a disc: the three Quick Launch lists (913F8224) and the Games tab
// (913F9D40); 660 joins a session in another game (Friends 9010BB68, flags 8000). item: XCONTENT_DATA of 512 bytes, file name at +264.
// The Guide closes itself when 0 comes back. Only for threads of the system (2): the dash has LaunchHook in front of it
static int LaunchContent(DWORD app, const char* path, BYTE* item, DWORD size, const char* file, void* data, DWORD flags)
{
    if (KeGetCurrentProcessType() == 2 && item && !memcmp(item + 264, "PRISM_", 6)) return PackageLaunch((const char*)item + 264, flags) ? 0 : 2;       // 2: its own error message
    return ((int (*)(DWORD, const char*, BYTE*, DWORD, const char*, void*, DWORD))0x816EFED0)(app, path, item, size, file, data, flags);
}

// ---- the switches ----
static void ReadSettings()                  // on a thread that can do file I/O
{
    char text[1024];
    DWORD got = 0;
    HANDLE f = CreateFileA("PrsmM:\\NXEfix\\nxefix.ini", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    ReadFile(f, text, sizeof(text) - 1, &got, NULL);
    CloseHandle(f);
    text[got] = 0;
    for (char* line = text; line; ) {
        if (!_strnicmp(line, "InGames=", 8)) g_memory.inGames = line[8] == '1';
        if (!_strnicmp(line, "Films=0", 7)) g_films = '0';
        line = strchr(line, '\n');
        if (line) line++;
    }
}
