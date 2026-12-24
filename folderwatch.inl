// Files that come and go while the dash runs, by whatever way: another FTP server, a debugger, a file manager. Included by gameindex.inl.
// The console can't be asked to tell of it, so a thread of the lowest priority looks every five seconds, and less often when a look takes long:
// it has a fortieth of the time. Names, sizes and dates only, no file is opened. The real scan starts when two looks in a row see the same
// change, so not again and again while something is being copied.
#define LOOK_EACH  5000
#define LOOK_SHARE 40
#define LOOK_FILES 60                       // ms for the games' own files; the next look goes on from there
#define KNOWN      0x10000                  // bytes: a bit for each game, by its path's hash
struct Looked { DWORD sum, next; bool known, moved; };
static struct {
    Looked games, music;
    DWORD at, oddId, oddStamp;              // which game is next; one whose file was another one the last time
} g_look;
static volatile LONG g_looking;

// end: behind the folder. The sum changes with everything in it, in any order. known: look into the folders that aren't games, they can be groups;
// first is what their paths in the index begin with
static DWORD LookInto(char* path, char* end, int depth, DWORD sum, const BYTE* known = NULL, const char* first = "")
{
    WIN32_FIND_DATAA fd;
    Cat(end, "\\*");
    HANDLE h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) return sum + 1;
    int n = 0;
    do {
        const DWORD length = (DWORD)strlen(fd.cFileName);
        if (fd.cFileName[0] == '.' || end - path + length > 250) continue;
        const bool folder = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const FILETIME& t = folder ? fd.ftCreationTime : fd.ftLastWriteTime;
        sum += Sum(Sum(folder ? 1 : fd.nFileSizeLow, &t, sizeof(t)), fd.cFileName, length);
        bool in = depth > 0;
        if (folder && known) {
            char name[260];
            Cat(Cat(name, first), fd.cFileName);
            const DWORD bit = Fnv(name) % (KNOWN * 8);
            in = !(known[bit / 8] & 1 << bit % 8);
        }
        if (folder && in) {
            *end = '\\';
            sum = LookInto(path, Cat(end + 1, fd.cFileName), depth ? depth - 1 : 0, sum);
        }
        if (!(++n & 63)) Sleep(1);
    } while (DashRunning() && FindNextFileA(h, &fd));
    FindClose(h);
    return sum;
}
static bool Moved(Looked& l, DWORD sum)     // it has changed, and has come to rest
{
    if (!l.known) { l.known = true; l.sum = sum; return false; }
    if (l.sum != sum) { l.sum = sum; l.moved = true; return false; }
    const bool is = l.moved;
    l.moved = false;
    return is;
}
static bool FilesMoved(GameIndex* x)        // a game's own file is gone or another one
{
    char path[300];
    const DWORD start = GetTickCount();
    for (int k = 0; k < x->count && GetTickCount() - start < LOOK_FILES; k++, g_look.at++) {
        GameRec* g = &x->games[g_look.at % x->count];
        GamePath(path, x, g);
        const DWORD stamp = Stamp(path), error = stamp ? 0 : GetLastError();
        if (stamp == g->stamp || (!stamp && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)) continue;
        if (g_look.oddId != g->id || g_look.oddStamp != stamp) {        // once more, the next time
            g_look.oddId = g->id;
            g_look.oddStamp = stamp;
            return false;
        }
        g_look.oddId = 0;
        g->created = 0;                     // the scan reads it again
        g_look.at++;
        return true;
    }
    return false;
}
static DWORD Due(DWORD start)
{
    const DWORD now = GetTickCount(), rest = (now - start) * LOOK_SHARE;
    return now + (rest > LOOK_EACH ? rest : LOOK_EACH);
}
static DWORD WINAPI LookThread(LPVOID)
{
    char path[300];
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    DWORD start = GetTickCount();
    if ((int)(start - g_look.games.next) >= 0 && Exists(ROOT "Content")) {      // no disk: nothing has gone
        const char* const roots[] = { g_gamesRoot, g_xboxRoot, g_homeRoot, ROOT "Content\\0000000000000000" };
        DWORD sum = 0;
        GameIndex* x = GamesGrab();
        BYTE* known = malloc(KNOWN);        // zeros
        bool moved = false;
        for (int i = 0; x && known && i < x->count; i++) {
            const DWORD bit = Fnv(x->text + x->games[i].path) % (KNOWN * 8);
            known[bit / 8] |= 1 << bit % 8;
        }
        for (int i = 0; i < 4; i++) if (roots[i][0]) sum = LookInto(path, Cat(path, roots[i]), 0, sum, i < 2 ? known : NULL, i ? "\\" : "");
        free(known);
        if (x && x->count) moved = FilesMoved(x);
        GamesPut(x);
        if (DashRunning() && (Moved(g_look.games, sum) || moved)) { LogNotify(0xE100000A, moved, GetTickCount() - start); g_rescan = true; }
        g_look.games.next = Due(start);
    }
    start = GetTickCount();
    if ((int)(start - g_look.music.next) >= 0) {
        const DWORD sum = LookInto(path, Cat(path, ROOT "Music"), 3, 0);
        if (DashRunning() && Moved(g_look.music, sum)) { LogNotify(0xE800000A, 0, GetTickCount() - start); LibraryScan(); }
        g_look.music.next = Due(start);
    }
    g_looking = 0;
    return 0;
}
static void LookTick()                      // every 2 s
{
    const DWORD now = GetTickCount();
    if (!g_loaded || !g_home || g_scans || g_making || g_rescan || g_ftp.wait || g_looking) return;     // the scan of the start does the first look's work
    if ((int)(now - g_look.games.next) < 0 && (int)(now - g_look.music.next) < 0) return;
    if (InterlockedCompareExchange(&g_looking, 1, 0)) return;
    if (!RunThread(LookThread, 5)) g_looking = 0;
}
