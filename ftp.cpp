// Compact FTP server, ported from Prism's FtpServer.cpp. Runs only while the FTP screen is open.
#include "plugin.h"
#include <winsockx.h>
#include <stdarg.h>

#define SESSIONS   4
#define XFER       (1024 * 1024)
#define PATHLEN    260
#define IDLE_MS    300000       // a client, or its transfer, at rest: a paused download, a PC that sleeps
#define IO_MS      30000
#define GIVE_MS    5000         // a transfer at rest for so long gives its file to whoever asks for it
#define PLACE_MS   60000        // a client that does nothing for so long gives its place to a new one
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)

struct KSTR { USHORT len, max; const char* buf; };
extern "C" {
    void RtlInitAnsiString(KSTR*, const char*);
    LONG ObCreateSymbolicLink(KSTR*, KSTR*);
    LONG ObDeleteSymbolicLink(KSTR*);
}

static const char* const kDrive[] = { "Hdd1:", "Usb0:", "Usb1:", "Usb2:", "MemUnit0:", "MemUnit1:", "OnboardMU:" };
static const char* const kDevice[] = { "\\Device\\Harddisk0\\Partition1", "\\Device\\Mass0", "\\Device\\Mass1",
    "\\Device\\Mass2", "\\Device\\Mu0", "\\Device\\Mu1", "\\Device\\BuiltInMuSfc" };
static const char* const kMonth[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
#define DRIVES 7

static volatile LONG g_stop;
static SOCKET g_listen = INVALID_SOCKET;
static HANDLE g_accept, g_thread[SESSIONS];
static char g_ip[16];
static DWORD g_mounted;
static volatile DWORD g_bytes;     // data moved so far, for the screen's transfer rate
DWORD FtpBytes() { return g_bytes; }
static volatile LONG g_gone;       // deleted and renamed: a game may be gone
DWORD FtpGone() { return g_gone; }
static volatile LONG g_clients;    // control connections open right now
int FtpClients() { return g_clients; }
static bool g_net;
static FtpXfer g_xfer[FTP_RECENT];         // as many as sessions: there is always one that no running transfer has
static volatile LONG g_xferTaken[FTP_RECENT], g_xferN;
int FtpRecent(FtpXfer* out)
{
    int count = 0;
    for (int live = 1; live >= 0; --live)
        for (LONG below = MAXLONG; count < FTP_RECENT; ) {
            int best = -1;
            for (int i = 0; i < FTP_RECENT; ++i) {
                const FtpXfer& x = g_xfer[i];
                if (x.number && x.number < below && (live ? x.live : x.done) && (best < 0 || x.number > g_xfer[best].number)) best = i;
            }
            if (best < 0) break;
            out[count] = g_xfer[best];
            below = out[count++].number;
        }
    return count;
}
static __forceinline FtpXfer& NewXfer(int& slot)          // in place of the oldest that has ended
{
    for (;;) {
        slot = -1;
        for (int i = 0; i < FTP_RECENT; ++i)
            if (!g_xferTaken[i] && (slot < 0 || g_xfer[i].number < g_xfer[slot].number)) slot = i;
        if (slot >= 0 && !InterlockedCompareExchange(&g_xferTaken[slot], 1, 0)) break;
    }
    memset(&g_xfer[slot], 0, sizeof(FtpXfer));
    return g_xfer[slot];
}

static struct { SOCKET socket; volatile DWORD idle; volatile bool leave; volatile DWORD file, give; } g_place[SESSIONS];
    // idle: since when it, or its transfer, is at rest, 0 if not. file: hash of the path it transfers, give: when another client last wanted that file

struct Session {
    int place;
    SOCKET ctl, pasv, data;
    sockaddr_in peer, port;
    bool active, user, authed;
    ULONGLONG rest;
    int inLen;
    char* buf;
    char cwd[PATHLEN], from[PATHLEN], in[1024];
};

static void Close(SOCKET& s)
{
    if (s != INVALID_SOCKET) closesocket(s);
    s = INVALID_SOCKET;
}

static bool Prepare(SOCKET s, bool local = true)       // 5802 keeps to the local network: a server outside is "unreachable" with it
{
    BOOL on = TRUE;
    u_long nonblocking = 1;
    if (local) setsockopt(s, SOL_SOCKET, 0x5802, (const char*)&on, sizeof(on));
    setsockopt(s, SOL_SOCKET, 0x5801, (const char*)&on, sizeof(on));
    return ioctlsocket(s, FIONBIO, &nonblocking) == 0;
}

SOCKET NetSocket(bool local)                // these three also for cdinfo.cpp
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET && !Prepare(s, local)) Close(s);
    return s;
}

static bool Wait(SOCKET s, bool write, DWORD ms)
{
    DWORD start = GetTickCount();
    while (!g_stop && GetTickCount() - start < ms) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        timeval tv = { 0, 100000 };
        int r = select(0, write ? NULL : &set, write ? &set : NULL, NULL, &tv);
        if (r > 0) return true;
        if (r < 0) return false;
    }
    return false;
}

static bool SendAll(SOCKET s, const char* p, int n)
{
    while (n > 0 && !g_stop) {
        int r = send(s, p, n, 0);
        if (r > 0) { p += r; n -= r; }
        else if (WSAGetLastError() != WSAEWOULDBLOCK || !Wait(s, true, IO_MS)) return false;
    }
    return n == 0;
}

// The CRT's printf drags stdio and a heap into the image (~20 KB). This handles
// only what is used here: %s %c %d %u %I64u, with width and zero padding.
static int Fmt(char* out, int cap, const char* f, ...)
{
    va_list a;
    va_start(a, f);
    int n = 0;
    bool cut = false;
    #define PUT(x) do { if (n < cap - 1) out[n++] = (char)(x); else cut = true; } while (0)
    for (; *f; ++f)
    {
        if (*f != '%') { PUT(*f); continue; }
        char pad = ' ';
        int width = 0;
        ++f;
        if (*f == '0') pad = '0';
        while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
        if (*f == 's') { const char* s = va_arg(a, const char*); while (*s) PUT(*s++); continue; }
        if (*f == 'c') { PUT(va_arg(a, int)); continue; }
        ULONGLONG v;
        if (*f == 'I') { f += 3; v = va_arg(a, ULONGLONG); }
        else v = va_arg(a, unsigned);
        char d[20];
        int k = 0;
        do d[k++] = (char)('0' + v % 10); while (v /= 10);
        while (width-- > k) PUT(pad);
        while (k) PUT(d[--k]);
    }
    #undef PUT
    va_end(a);
    out[n] = 0;
    return cut ? -1 : n;
}

static void Reply(Session& s, const char* text)
{
    char line[600];
    int n = Fmt(line, sizeof(line) - 1, "%s\r\n", text);
    if (n > 0) SendAll(s.ctl, line, n);
}

static bool ReadLine(Session& s, char* out)
{
    for (;;) {
        for (int i = 0; i < s.inLen; ++i) {
            if (s.in[i] != '\n') continue;
            int n = (i && s.in[i - 1] == '\r') ? i - 1 : i;
            memcpy(out, s.in, n);
            out[n] = 0;
            s.inLen -= i + 1;
            memmove(s.in, s.in + i + 1, s.inLen);
            return true;
        }
        if (s.inLen == sizeof(s.in)) return false;
        // xam has no keep-alive for sockets: AcceptThread asks a client that may be gone to leave when it needs the place
        int r = -1;
        const DWORD start = GetTickCount();
        g_place[s.place].idle = start | 1;
        while (!g_stop && !g_place[s.place].leave && GetTickCount() - start < IDLE_MS) {
            r = recv(s.ctl, s.in + s.inLen, sizeof(s.in) - s.inLen, 0);
            if (r >= 0 || WSAGetLastError() != WSAEWOULDBLOCK) break;
            Wait(s.ctl, false, 100);
        }
        g_place[s.place].idle = 0;
        if (r <= 0) return false;
        s.inLen += r;
    }
}

// Not the CRT's _stricmp: its locale and errno paths need CRT startup, which a plugin
// never runs. b matches the first n characters of a, ignoring ASCII case.
static bool Same(const char* a, const char* b, int n)
{
    for (int i = 0; i < n; ++i)
        if ((a[i] | ((unsigned)(a[i] - 'A') < 26 ? 32 : 0)) != (b[i] | ((unsigned)(b[i] - 'A') < 26 ? 32 : 0))) return false;
    return true;
}

static bool Is(const char* a, const char* b) { int n = (int)strlen(b); return (int)strlen(a) == n && Same(a, b, n); }

// Virtual paths are "/" or "/Hdd1:/dir/file"; only the listed drives are reachable.
static bool Resolve(const char* cwd, const char* p, char* out)
{
    int n = 0;
    if (*p != '/') {
        strcpy(out, cwd);
        n = (int)strlen(out);
        if (n == 1) n = 0;
    }
    while (*p) {
        while (*p == '/') ++p;
        int len = 0;
        while (p[len] && p[len] != '/') ++len;
        if (!len) break;
        if (len == 2 && p[0] == '.' && p[1] == '.') {
            while (n && out[--n] != '/') {}
        } else if (len != 1 || p[0] != '.') {
            if (n + len + 2 >= PATHLEN) return false;
            if (!n) {
                int i = 0;
                while (i < DRIVES && ((int)strlen(kDrive[i]) != len || !Same(p, kDrive[i], len))) ++i;
                if (i == DRIVES) return false;
            } else {
                for (int i = 0; i < len; ++i) {
                    char c = p[i];
                    if ((unsigned char)c < 32 || c == '\\' || c == '*' || c == '?' || c == ':' || c == '"' || c == '<' || c == '>' || c == '|') return false;
                }
            }
            out[n++] = '/';
            memcpy(out + n, p, len);
            n += len;
        }
        p += len;
    }
    if (!n) out[n++] = '/';
    out[n] = 0;
    return true;
}

// "/Hdd1:/a" -> "Hdd1:\a". Fails for the virtual root.
static bool Native(const char* v, char* out)
{
    if (!v[1]) return false;
    int n = 0;
    for (++v; *v; ++v) out[n++] = *v == '/' ? '\\' : *v;
    if (out[n - 1] == ':') out[n++] = '\\';
    out[n] = 0;
    return true;
}

static bool Target(Session& s, const char* arg, char* native)
{
    char v[PATHLEN];
    return *arg && Resolve(s.cwd, arg, v) && Native(v, native);
}

// The data connection rests: does the client call it off (ABOR), or has it gone? Other commands wait for ReadLine.
static bool CalledOff(Session& s)
{
    for (int r = 0; s.inLen < (int)sizeof(s.in); s.inLen += r) {
        r = recv(s.ctl, s.in + s.inLen, sizeof(s.in) - s.inLen, 0);
        if (r < 0 && WSAGetLastError() == WSAEWOULDBLOCK) break;
        if (r <= 0) return true;
    }
    for (int i = 0; i + 4 <= s.inLen; ++i)
        if ((!i || s.in[i - 1] == '\n' || (BYTE)s.in[i - 1] >= 0xF0) && Same(s.in + i, "ABOR", 4)) return true;
    return false;
}

static bool GiveUp(Session& s, DWORD start, DWORD most)     // nothing has come or gone since start
{
    const DWORD ms = GetTickCount() - start;
    return ms >= most || (ms >= GIVE_MS && g_place[s.place].give && (int)(GetTickCount() - g_place[s.place].give) < 2000) || CalledOff(s);
}

// The transfer rests since start, and send has just failed. It goes on resting until somebody needs its file or its place.
// called: before the call. An error at once is no time-out: xam says WSAETIMEDOUT for a connection it has given up as well, again and again
static bool Ended(Session& s, DWORD start, DWORD called)
{
    if (WSAGetLastError() != WSAETIMEDOUT || GetTickCount() - called < 500) return true;
    g_place[s.place].idle = start | 1;
    return g_place[s.place].leave || GiveUp(s, start, IDLE_MS);
}

static bool WaitData(Session& s, SOCKET data, bool write)
{
    const DWORD start = GetTickCount();
    for (;;) {
        const DWORD now = GetTickCount();
        if (Wait(data, write, 1000)) return true;
        if (g_stop || GetTickCount() - now < 900 || GiveUp(s, start, IO_MS)) return false;     // under 900: an error, not the time
    }
}

static bool OpenData(Session& s, bool store = false)
{
    Close(s.data);
    if (s.active) {
        s.data = NetSocket(true);
        if (s.data == INVALID_SOCKET) return false;
        if (connect(s.data, (sockaddr*)&s.port, sizeof(s.port)) != 0 && WSAGetLastError() != WSAEWOULDBLOCK) return false;
        sockaddr_in to;
        int size = sizeof(to);
        // for xam a refused connection can be written to as well. Only one that stands has a peer
        if (!WaitData(s, s.data, true) || getpeername(s.data, (sockaddr*)&to, &size)) return false;
    } else {
        if (s.pasv == INVALID_SOCKET || !WaitData(s, s.pasv, false)) return false;
        sockaddr_in from;
        int size = sizeof(from);
        s.data = accept(s.pasv, (sockaddr*)&from, &size);
        Close(s.pasv);
        if (s.data == INVALID_SOCKET || from.sin_addr.s_addr != s.peer.sin_addr.s_addr || !Prepare(s.data)) return false;
    }
    // Sending is as in Prism: blocking, no select per chunk. The one-second timeout keeps FtpStop responsive.
    // Not so receiving: when a recv of xam times out while data comes in, that data is lost, without an error. An
    // upload that paused for a second then missed up to 180 KB in its middle. That socket stays non-blocking.
    u_long blocking = 0;
    int timeout = 1000;
    if (!store && (ioctlsocket(s.data, FIONBIO, &blocking) ||
        setsockopt(s.data, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeout, sizeof(timeout))))
        return false;
    int bytes = 48 * 1024;
    int window = 64 * 1024;
    BOOL on = TRUE;
    setsockopt(s.data, SOL_SOCKET, SO_RCVBUF, (const char*)&window, sizeof(window));
    setsockopt(s.data, SOL_SOCKET, SO_SNDBUF, (const char*)&bytes, sizeof(bytes));
    setsockopt(s.data, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof(on));
    return true;
}

// On the blocking data socket
static bool SendData(Session& c, const char* p, int n)
{
    const SOCKET s = c.data;
    DWORD start = GetTickCount();
    while (n > 0 && !g_stop) {
        const DWORD called = GetTickCount();
        int r = send(s, p, n, 0);
        if (r > 0) { p += r; n -= r; g_bytes += r; start = GetTickCount(); g_place[c.place].idle = 0; }
        else if (r == 0 || Ended(c, start, called)) return false;
    }
    return n == 0;
}

// On the non-blocking one
static int RecvData(Session& c, char* p, int n)
{
    const DWORD start = GetTickCount();
    while (!g_stop) {
        const int r = recv(c.data, p, n, 0);
        if (r > 0) { g_bytes += r; g_place[c.place].idle = 0; }
        if (r >= 0) return r;
        if (WSAGetLastError() != WSAEWOULDBLOCK) return -1;
        const DWORD called = GetTickCount();
        if (Wait(c.data, false, 1000)) continue;
        if (GetTickCount() - called < 500) return -1;           // an error, not the time
        g_place[c.place].idle = start | 1;                      // it rests, until somebody needs its file or its place
        if (g_place[c.place].leave || GiveUp(c, start, IDLE_MS)) return -1;
    }
    return -1;
}

static void Passive(Session& s, bool extended)
{
    Close(s.pasv);
    s.active = false;
    s.pasv = NetSocket(true);
    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    int size = sizeof(a);
    if (s.pasv == INVALID_SOCKET || bind(s.pasv, (sockaddr*)&a, sizeof(a)) || listen(s.pasv, 1) ||
        getsockname(s.pasv, (sockaddr*)&a, &size)) {
        Close(s.pasv);
        Reply(s, "425 Cannot open passive socket");
        return;
    }
    int port = ntohs(a.sin_port);
    char text[96];
    if (extended) {
        Fmt(text, sizeof(text), "229 Entering Extended Passive Mode (|||%d|)", port);
    } else {
        char ip[16];
        strcpy(ip, g_ip);
        for (char* c = ip; *c; ++c) if (*c == '.') *c = ',';
        Fmt(text, sizeof(text), "227 Entering Passive Mode (%s,%d,%d)", ip, port >> 8, port & 255);
    }
    Reply(s, text);
}

static __forceinline void Port(Session& s, const char* p)
{
    DWORD v[6];
    int i = 0;
    for (; i < 6; ++i) {
        if (*p < '0' || *p > '9') break;
        DWORD x = 0;
        while (*p >= '0' && *p <= '9' && x < 256) x = x * 10 + (*p++ - '0');
        if (x > 255 || *p != (i < 5 ? ',' : 0)) break;
        v[i] = x;
        if (i < 5) ++p;
    }
    Close(s.pasv);
    s.active = false;
    DWORD ip = i == 6 ? (v[0] << 24) | (v[1] << 16) | (v[2] << 8) | v[3] : 0;
    DWORD port = i == 6 ? (v[4] << 8) | v[5] : 0;
    if (i != 6 || port < 1024 || htonl(ip) != s.peer.sin_addr.s_addr) { Reply(s, "501 Invalid PORT"); return; }
    s.port = s.peer;
    s.port.sin_port = htons((u_short)port);
    s.active = true;
    Reply(s, "200 PORT accepted");
}

static DWORD Hash(const char* path)         // never 0 for one of ours
{
    DWORD hash = 1;
    while (*path) hash = hash * 33 + (*path++ | 32);
    return hash;
}

// An upload over an existing file goes to a part next to it, ~ and a hash of the name, and takes its place when all of it
// has come: until then the old file is whole. A part that was cut off stays, also after the screen has closed. Clients go on
// at the size the server tells for the file, so for a file with a part that is the part's: with the old file's they would
// send the rest of the new one behind the old one.
#define PARTLEN    13
static const char* Base(const char* path)
{
    const char* base = path;
    for (; *path; ++path) if (*path == '\\') base = path + 1;
    return base;
}
static void PartPath(const char* path, char* out)          // out: PATHLEN + PARTLEN
{
    const int n = (int)(Base(path) - path);
    const DWORD hash = Hash(path + n);
    memcpy(out, path, n);
    out += n;
    *out++ = '~';
    for (int i = 28; i >= 0; i -= 4) *out++ = "0123456789abcdef"[(hash >> i) & 15];
    strcpy(out, ".ftp");
}
static DWORD PartHash(const char* name)     // 0: not the name of a part
{
    DWORD hash = 0;
    if ((int)strlen(name) != PARTLEN || name[0] != '~' || !Same(name + 9, ".ftp", 4)) return 0;
    for (int i = 1; i < 9; ++i) {
        const int c = name[i] | 32, v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return 0;
        hash = hash << 4 | v;
    }
    return hash;
}
// what the client is told of a file or folder
static bool Stat(const char* path, WIN32_FILE_ATTRIBUTE_DATA& d)
{
    char part[PATHLEN + PARTLEN];
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) return false;
    if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return true;
    WIN32_FILE_ATTRIBUTE_DATA p;
    PartPath(path, part);
    if (GetFileAttributesExA(part, GetFileExInfoStandard, &p)) d = p;
    return true;
}
static void DropPart(const char* path)
{
    char part[PATHLEN + PARTLEN];
    PartPath(path, part);
    if (GetFileAttributesA(part) != INVALID_FILE_ATTRIBUTES) DeleteFileA(part);
}

static void Stamp(char* out, int cap, const FILETIME& time)
{
    SYSTEMTIME t;
    memset(&t, 0, sizeof(t));
    FileTimeToSystemTime(&time, &t);
    Fmt(out, cap, "%04d%02d%02d%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
}

enum { LONG_LIST, NAMES, FACTS };           // LIST, NLST, MLSD
#define LISTLINE 400
static ULONGLONG Ticks(const FILETIME& t) { return ((ULONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime; }
static int Facts(char* line, DWORD attr, ULONGLONG size, const FILETIME& time, const char* name)
{
    char when[16];
    Stamp(when, sizeof(when), time);
    if (attr & FILE_ATTRIBUTE_DIRECTORY) return Fmt(line, LISTLINE, "type=dir;modify=%s; %s\r\n", when, name);
    return Fmt(line, LISTLINE, "type=file;size=%I64u;modify=%s; %s\r\n", size, when, name);
}
static int ListEntry(char* line, const WIN32_FIND_DATAA& f, int kind, const FILETIME& now)       // its length
{
    if (kind == FACTS) return Facts(line, f.dwFileAttributes, ((ULONGLONG)f.nFileSizeHigh << 32) | f.nFileSizeLow, f.ftLastWriteTime, f.cFileName);
    if (kind == NAMES) return Fmt(line, LISTLINE, "%s\r\n", f.cFileName);
    SYSTEMTIME t;
    memset(&t, 0, sizeof(t));
    FileTimeToSystemTime(&f.ftLastWriteTime, &t);
    char when[8];
    // as ls does: the time for the last half year, the year for older ones (and for the future). UTC, as MDTM
    if (Ticks(now) - Ticks(f.ftLastWriteTime) < 182 * 864000000000ull) Fmt(when, sizeof(when), "%02d:%02d", t.wHour, t.wMinute);
    else Fmt(when, sizeof(when), "%5d", t.wYear);
    return Fmt(line, LISTLINE, "%crw-r--r-- 1 xbox xbox %I64u %s %02d %s %s\r\n",
        (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 'd' : '-',
        ((ULONGLONG)f.nFileSizeHigh << 32) | f.nFileSizeLow,
        kMonth[(t.wMonth + 11) % 12], t.wDay, when, f.cFileName);
}

#define PARTS      8                       // of one folder, that a listing knows
static void List(Session& s, const char* arg, int kind)
{
    while (kind != FACTS && *arg == '-') {
        while (*arg && *arg != ' ') ++arg;
        while (*arg == ' ') ++arg;
    }
    char v[PATHLEN], path[PATHLEN + 4];
    DWORD attr = 0;
    if (!Resolve(s.cwd, *arg ? arg : ".", v) ||
        (Native(v, path) && (attr = GetFileAttributesA(path)) == INVALID_FILE_ATTRIBUTES)) {
        Reply(s, "550 Not found");
        return;
    }
    if (kind == FACTS && v[1] && !(attr & FILE_ATTRIBUTE_DIRECTORY)) { Reply(s, "501 Not a folder"); return; }
    Reply(s, "150 Opening data connection");
    if (!OpenData(s)) { Close(s.data); Reply(s, "425 Data connection failed"); return; }
    bool ok = true;
    if (!v[1]) {
        for (int i = 0; ok && i < DRIVES; ++i) {
            char line[96];
            Fmt(line, sizeof(line), "%s\\", kDrive[i]);
            if (GetFileAttributesA(line) == INVALID_FILE_ATTRIBUTES) continue;
            int n = Fmt(line, sizeof(line), kind == NAMES ? "%s\r\n" : kind == FACTS ? "type=dir; %s\r\n" : "drwxr-xr-x 1 xbox xbox 0 Jan 01  2000 %s\r\n", kDrive[i]);
            ok = SendData(s, line, n);
        }
    } else {
        WIN32_FIND_DATAA f, part[PARTS];
        int parts = 0;
        if (attr & FILE_ATTRIBUTE_DIRECTORY) {
            if (path[strlen(path) - 1] != '\\') strcat(path, "\\");
            const int dir = (int)strlen(path);
            strcpy(path + dir, "*.ftp");
            HANDLE all = FindFirstFileA(path, &f);
            if (all != INVALID_HANDLE_VALUE) {
                do if (PartHash(f.cFileName) && parts < PARTS) { f.dwReserved0 = 0; part[parts++] = f; } while (FindNextFileA(all, &f));
                FindClose(all);
            }
            strcpy(path + dir, "*");
        }
        char lines[2800];           // two packets: one for each file is slow
        int n = 0;
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        HANDLE find = FindFirstFileA(path, &f);
        DWORD end = GetLastError();
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (n > (int)sizeof(lines) - LISTLINE) { ok = SendData(s, lines, n); n = 0; }
                const DWORD own = PartHash(f.cFileName);
                bool later = false;
                if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) for (int i = 0; i < parts; ++i) {
                    const DWORD hash = PartHash(part[i].cFileName);
                    if (own == hash) later = true;
                    else if (hash && hash == Hash(f.cFileName)) {
                        f.nFileSizeHigh = part[i].nFileSizeHigh;
                        f.nFileSizeLow = part[i].nFileSizeLow;
                        f.ftLastWriteTime = part[i].ftLastWriteTime;
                        part[i].dwReserved0 = PARTLEN;      // its file is there
                    }
                }
                if (!later) n += ListEntry(lines + n, f, kind, now);
            } while (ok && FindNextFileA(find, &f));
            end = GetLastError();
            FindClose(find);
            // a part without its file is all there is of it
            for (int i = 0; ok && i < parts; ++i) {
                if (part[i].dwReserved0 == PARTLEN) continue;
                if (n > (int)sizeof(lines) - LISTLINE) { ok = SendData(s, lines, n); n = 0; }
                n += ListEntry(lines + n, part[i], kind, now);
            }
        }
        // a disk that went away is not the end of the folder: the client would take the rest for deleted
        if (ok) ok = SendData(s, lines, n) && (end == ERROR_NO_MORE_FILES || end == ERROR_FILE_NOT_FOUND);
    }
    Close(s.data);
    Reply(s, ok ? "226 Done" : "426 Transfer aborted");
}

// The disk and the network run side by side: s.buf is a ring of SLOTS blocks,
// the session's thread works the socket and a second thread works the file.
#define SLOTS      4
#define SLOT       (XFER / SLOTS)

struct Pipe
{
    HANDLE file, filled, empty;
    char* buf;
    bool store;
    volatile bool quit;     // download given up: the reader stops
    volatile DWORD failed;  // why the file could not be written or read
    int len[SLOTS];         // 0 ends the stream
};

static DWORD WINAPI DiskThread(LPVOID arg)
{
    Pipe& p = *(Pipe*)arg;
    for (int i = 0; ; i = (i + 1) % SLOTS) {
        WaitForSingleObject(p.store ? p.filled : p.empty, INFINITE);
        if (p.quit) break;
        int n = p.store ? p.len[i] : SLOT;
        if (p.store && !n) break;
        DWORD done = 0;
        if (p.store) {
            // After a failure the blocks are still taken, so the receiver never waits for ever.
            if (!p.failed) {
                if (!WriteFile(p.file, p.buf + i * SLOT, n, &done, NULL)) p.failed = GetLastError() | (1u << 31);
                else if (done != (DWORD)n) p.failed = ERROR_DISK_FULL | (1u << 31);
            }
        } else if (!ReadFile(p.file, p.buf + i * SLOT, n, &done, NULL)) {
            p.failed = 1;
            done = 0;
        }
        if (!p.store) p.len[i] = done;
        ReleaseSemaphore(p.store ? p.empty : p.filled, 1, NULL);
        if (!p.store && !done) break;
    }
    return 0;
}

static const char* Refused()                // why a name could not be opened or made
{
    const DWORD e = GetLastError();
    return e == ERROR_INVALID_NAME ? "553 Not a name for this disk: at most 42 characters, none of \"*+,:;<=>?\\|" :
        e == ERROR_SHARING_VIOLATION ? "450 The file is in use" : "550 Failed";
}

// Something with this file has failed since start. In use: often by the same client's transfer from before its network went away,
// which waits for the rest of it. That one is asked to give it up. true: try again
static bool Again(const char* path, DWORD start)
{
    if (GetLastError() != ERROR_SHARING_VIOLATION || g_stop || GetTickCount() - start > 2500) return false;
    const DWORD hash = Hash(path);
    for (int i = 0; i < SESSIONS; ++i) if (g_place[i].file == hash) g_place[i].give = GetTickCount() | 1;
    Sleep(100);
    return true;
}

// The part takes the place of the file. false: the file is still there, or, if that fails, all of the new one as the part
static bool Replace(const char* part, const char* path)
{
    const DWORD start = GetTickCount();
    bool gone;
    do gone = DeleteFileA(path) != 0; while (!gone && Again(path, start));
    return gone && MoveFileA(part, path);
}

static void Transfer(Session& s, const char* arg, bool store, bool append)
{
    char path[PATHLEN], part[PATHLEN + PARTLEN];
    bool replace = false;
    if (!s.buf) s.buf = (char*)VirtualAlloc(NULL, XFER, MEM_COMMIT, PAGE_READWRITE);
    if (!s.buf) { Reply(s, "451 Out of memory"); return; }
    HANDLE file = INVALID_HANDLE_VALUE;
    const DWORD how = !store || (s.rest && !append) ? OPEN_EXISTING : OPEN_ALWAYS;
    SetLastError(0);
    const DWORD start = GetTickCount();
    const bool target = Target(s, arg, path);
    if (target) PartPath(path, part);
    // the client has been told the size of the part, and would stop there: half of the old file, and no word of it
    if (target && !store && GetFileAttributesA(part) != INVALID_FILE_ATTRIBUTES && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
        Reply(s, "450 A newer one was only sent in part: send it again. The old one is still in its place");
        return;
    }
    if (target && store) {
        WIN32_FILE_ATTRIBUTE_DATA d;
        const bool old = GetFileAttributesExA(path, GetFileExInfoStandard, &d) && !(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (d.nFileSizeLow || d.nFileSizeHigh);
        const bool begun = GetFileAttributesA(part) != INVALID_FILE_ATTRIBUTES;
        replace = old && (begun || (!append && !s.rest));
        if (begun && !old) DeleteFileA(part);
        if (replace) {      // is the old one in use? Better to know now than when all has come
            SetLastError(0);
            do file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
            while (file == INVALID_HANDLE_VALUE && Again(path, start));
            if (file == INVALID_HANDLE_VALUE) { Reply(s, Refused()); return; }
            CloseHandle(file);
            file = INVALID_HANDLE_VALUE;
        }
        SetLastError(0);
    }
    const char* const name = replace ? part : path;
    if (target)
        do file = CreateFileA(name, store ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ, NULL, how, 0, NULL);
        while (file == INVALID_HANDLE_VALUE && Again(path, start));
    const bool made = how == OPEN_ALWAYS && GetLastError() != ERROR_ALREADY_EXISTS;
    if (file == INVALID_HANDLE_VALUE) { Reply(s, Refused()); return; }
    g_place[s.place].give = 0;
    g_place[s.place].file = Hash(path); // until Serve is done with this command
    bool ok = true;
    DWORD high = 0;
    const DWORD low = GetFileSize(file, &high);
    const ULONGLONG size = ((ULONGLONG)high << 32) | low;
    if (append) s.rest = size;
    if (s.rest > size) {
        CloseHandle(file);
        Reply(s, "554 The file ends before that");
        return;
    }
    LONG to = (LONG)(s.rest >> 32);
    SetFilePointer(file, (LONG)s.rest, &to, FILE_BEGIN);
    Reply(s, "150 Opening data connection");
    // an old file is cut only now: without a data connection it stays as it was
    if (!OpenData(s, store) || (store && s.rest < size && !SetEndOfFile(file))) {
        Close(s.data);
        CloseHandle(file);
        if (made && !size) DeleteFileA(name);       // the empty one of just now: the client would find a file when it tries again
        Reply(s, "425 Data connection failed");
        return;
    }
    int slot;
    FtpXfer& x = NewXfer(slot);
    {
        const char* base = path;
        for (const char* c = path; *c; ++c) if (*c == '\\' || *c == '/') base = c + 1;
        strncpy(x.name, base, sizeof(x.name) - 1);
    }
    x.store = store;
    x.size = store ? 0 : size;
    x.bytes = s.rest;
    x.number = InterlockedIncrement(&g_xferN);
    x.live = true;
    Pipe p;
    memset(&p, 0, sizeof(p));
    p.file = file;
    p.buf = s.buf;
    p.store = store;
    p.filled = CreateSemaphoreA(NULL, 0, SLOTS + 1, NULL);
    p.empty = CreateSemaphoreA(NULL, SLOTS, SLOTS + 1, NULL);
    HANDLE thread = p.filled && p.empty ? CreateThread(NULL, 0x4000, DiskThread, &p, CREATE_SUSPENDED, NULL) : NULL;
    if (thread) {
        XSetThreadProcessor(thread, GetCurrentProcessorNumber() ^ 1);   // the core's other half
        ResumeThread(thread);
    }
    ok = thread != NULL;
    ULONGLONG total = 0;
    DWORD began = GetTickCount();
    for (int i = 0; thread; i = (i + 1) % SLOTS) {
        char* block = s.buf + i * SLOT;
        WaitForSingleObject(store ? p.empty : p.filled, INFINITE);
        if (store) {
            // What arrived before an error is kept, for the client to resume.
            int have = 0, r = 1;
            while (have < SLOT && !p.failed) {
                r = RecvData(s, block + have, SLOT - have);
                if (r <= 0) break;
                have += r;
            }
            total += have;
            x.bytes = s.rest + total;
            p.len[i] = have;
            ReleaseSemaphore(p.filled, 1, NULL);
            if (r <= 0 || p.failed || g_stop) {
                ok = r >= 0 && !g_stop;
                if (have) {     // a last, empty block to end the writer
                    WaitForSingleObject(p.empty, INFINITE);
                    p.len[(i + 1) % SLOTS] = 0;
                    ReleaseSemaphore(p.filled, 1, NULL);
                }
                break;
            }
        } else {
            int n = p.len[i];
            if (!n) break;
            ok = !g_stop && SendData(s, block, n);
            if (!ok) {
                p.quit = true;
                ReleaseSemaphore(p.empty, 1, NULL);
                break;
            }
            total += n;
            x.bytes = s.rest + total;
            ReleaseSemaphore(p.empty, 1, NULL);
        }
    }
    if (thread) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
    ok = ok && !p.failed;
    if (p.filled) CloseHandle(p.filled);
    if (p.empty) CloseHandle(p.empty);
    CloseHandle(file);
    Close(s.data);
    const char* kept = NULL;
    if (replace) {
        if (p.failed || (!ok && !(s.rest + total))) DeleteFileA(part);      // nothing to go on with
        else if (ok && !Replace(part, path)) {
            kept = Refused();
            if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) DeleteFileA(part);
            ok = false;
        }
    }
    x.done = ok;
    x.live = false;
    InterlockedExchange(&g_xferTaken[slot], 0);
    if (!ok) { Reply(s, kept ? kept : !p.failed ? "426 Transfer aborted" : !store ? "451 Cannot read the file" :
        (p.failed & 0xFFFF) == ERROR_DISK_FULL ? "552 Cannot write: the disk is full, or the file would be over 4 GB" : "451 Cannot write: the disk was removed or has an error"); return; }
    char line[64];
    Fmt(line, sizeof(line), "226 Done: %I64u KB in %u ms", total / 1024, GetTickCount() - began);
    Reply(s, line);
}

static void Serve(Session& s)
{
    char line[1024], path[PATHLEN], v[PATHLEN], text[PATHLEN + 32];
    Reply(s, "220 Xbox 360 FTP ready");
    while (ReadLine(s, line)) {
        char* arg = strchr(line, ' ');
        if (arg) *arg++ = 0; else arg = line + strlen(line);
        const char* c = line;
        while ((BYTE)*c >= 0xF0) ++c;               // Telnet's signs before ABOR
        if ((*c == 'X' || *c == 'x') && strlen(c) == 4) ++c;    // XMKD, XRMD, XPWD, XCWD: ftp.exe of Windows says it so
        if (Is(c, "QUIT")) { Reply(s, "221 Bye"); return; }
        else if (Is(c, "USER")) { s.user = !strcmp(arg, "xbox"); s.authed = false; Reply(s, "331 Password required"); }
        else if (Is(c, "PASS")) { s.authed = s.user && !strcmp(arg, "xbox"); Reply(s, s.authed ? "230 Logged in" : "530 Login incorrect"); }
        else if (Is(c, "SYST")) Reply(s, "215 UNIX Type: L8");
        else if (Is(c, "FEAT")) Reply(s, "211-Features\r\n EPSV\r\n PASV\r\n SIZE\r\n MDTM\r\n REST STREAM\r\n UTF8\r\n MLST type*;size*;modify*;\r\n MFMT\r\n211 End");
        // names are UTF-8 for xam: without this a client sends them in the PC's own code page and the console can't open the file
        else if (Is(c, "OPTS")) Reply(s, Is(arg, "UTF8 ON") || Is(arg, "UTF8") ? "200 OK" : "501 Unknown option");
        else if (Is(c, "NOOP")) Reply(s, "200 OK");
        else if (!s.authed) Reply(s, "530 Log in first");
        else if (Is(c, "PWD")) { Fmt(text, sizeof(text), "257 \"%s\"", s.cwd); Reply(s, text); }
        else if (Is(c, "TYPE")) Reply(s, (*arg == 'A' || *arg == 'a' || *arg == 'I' || *arg == 'i') ? "200 OK" : "504 Unsupported");
        else if (Is(c, "MODE")) Reply(s, Is(arg, "S") ? "200 OK" : "504 Unsupported");
        else if (Is(c, "STRU")) Reply(s, Is(arg, "F") ? "200 OK" : "504 Unsupported");
        else if (Is(c, "PASV")) Passive(s, false);
        else if (Is(c, "EPSV")) Passive(s, true);
        else if (Is(c, "PORT")) Port(s, arg);
        else if (Is(c, "ABOR")) { Close(s.pasv); Reply(s, "226 OK"); }
        else if (Is(c, "REST")) {
            s.rest = 0;
            while (*arg >= '0' && *arg <= '9') s.rest = s.rest * 10 + (*arg++ - '0');
            Reply(s, "350 Restart position set");
        }
        else if (Is(c, "CWD") || Is(c, "CDUP")) {
            DWORD a = 0;
            if (Resolve(s.cwd, Is(c, "CDUP") ? ".." : arg, v) &&
                (!Native(v, path) || ((a = GetFileAttributesA(path)) != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)))) {
                strcpy(s.cwd, v);
                Reply(s, "250 OK");
            } else Reply(s, "550 No such directory");
        }
        else if (Is(c, "LIST") || Is(c, "NLST")) { List(s, arg, Is(c, "NLST") ? NAMES : LONG_LIST); s.rest = 0; }
        else if (Is(c, "MLSD")) { List(s, arg, FACTS); s.rest = 0; }
        else if (Is(c, "RETR") || Is(c, "STOR") || Is(c, "APPE")) { Transfer(s, arg, !Is(c, "RETR"), Is(c, "APPE")); g_place[s.place].file = 0; s.rest = 0; }
        else if (Is(c, "SIZE") || Is(c, "MDTM")) {
            WIN32_FILE_ATTRIBUTE_DATA d;
            if (Target(s, arg, path) && Stat(path, d) && !(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                strcpy(text, "213 ");
                if (Is(c, "SIZE")) Fmt(text, sizeof(text), "213 %I64u", ((ULONGLONG)d.nFileSizeHigh << 32) | d.nFileSizeLow);
                else Stamp(text + 4, sizeof(text) - 4, d.ftLastWriteTime);
                Reply(s, text);
            } else Reply(s, "550 Not a file");
        }
        else if (Is(c, "MLST")) {
            WIN32_FILE_ATTRIBUTE_DATA d;
            memset(&d, 0, sizeof(d));
            d.dwFileAttributes = FILE_ATTRIBUTE_DIRECTORY;
            char entry[LISTLINE];
            if (!Resolve(s.cwd, *arg ? arg : ".", v) || (Native(v, path) && !Stat(path, d))) Reply(s, "550 Not found");
            else {
                if (v[1]) Facts(entry, d.dwFileAttributes, ((ULONGLONG)d.nFileSizeHigh << 32) | d.nFileSizeLow, d.ftLastWriteTime, v);
                else strcpy(entry, "type=dir; /\r\n");
                Reply(s, "250-Listing");
                SendAll(s.ctl, " ", 1);
                SendAll(s.ctl, entry, (int)strlen(entry));
                Reply(s, "250 End");
            }
        }
        else if (Is(c, "MFMT")) {               // MFMT YYYYMMDDHHMMSS name
            WORD d[14];
            int n = 0;
            for (; n < 14 && arg[n] >= '0' && arg[n] <= '9'; ++n) d[n] = arg[n] - '0';
            SYSTEMTIME t;
            FILETIME time;
            memset(&t, 0, sizeof(t));
            if (n == 14 && arg[14] == ' ') {
                t.wYear = d[0] * 1000 + d[1] * 100 + d[2] * 10 + d[3];
                t.wMonth = d[4] * 10 + d[5];
                t.wDay = d[6] * 10 + d[7];
                t.wHour = d[8] * 10 + d[9];
                t.wMinute = d[10] * 10 + d[11];
                t.wSecond = d[12] * 10 + d[13];
            }
            if (t.wYear < 1980 || t.wYear > 2107 || !SystemTimeToFileTime(&t, &time)) Reply(s, "501 Not a time and a name");
            else {
                const DWORD start = GetTickCount();
                HANDLE file = INVALID_HANDLE_VALUE;
                SetLastError(0);
                if (Target(s, arg + 15, path)) do file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
                    while (file == INVALID_HANDLE_VALUE && Again(path, start));
                const bool ok = file != INVALID_HANDLE_VALUE && SetFileTime(file, NULL, NULL, &time);
                const char* const why = ok ? NULL : Refused();
                if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
                if (ok) {
                    arg[14] = 0;
                    Fmt(text, sizeof(text), "213 Modify=%s; %s", arg, arg + 15);
                    Reply(s, text);
                } else Reply(s, why);
            }
        }
        else if (Is(c, "DELE")) {
            const DWORD start = GetTickCount();
            bool ok = false;
            SetLastError(0);
            if (Target(s, arg, path)) do ok = DeleteFileA(path) != 0; while (!ok && Again(path, start));
            const char* const why = Refused();
            if (ok) { InterlockedIncrement(&g_gone); DropPart(path); }
            Reply(s, ok ? "250 Deleted" : why);
        }
        else if (Is(c, "MKD")) { SetLastError(0); Reply(s, Target(s, arg, path) && CreateDirectoryA(path, NULL) ? "257 Created" : Refused()); }
        else if (Is(c, "RMD")) {
            SetLastError(0);
            const bool ok = Target(s, arg, path) && RemoveDirectoryA(path);
            const DWORD e = GetLastError();
            if (ok) InterlockedIncrement(&g_gone);
            Reply(s, ok ? "250 Removed" : e == ERROR_DIR_NOT_EMPTY ? "550 The folder is not empty" :
                e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? "550 Not found" : Refused());
        }
        else if (Is(c, "RNFR")) {
            if (Target(s, arg, s.from) && GetFileAttributesA(s.from) != INVALID_FILE_ATTRIBUTES) Reply(s, "350 Ready for RNTO");
            else { s.from[0] = 0; Reply(s, "550 Not found"); }
        }
        else if (Is(c, "RNTO")) {
            // FATX moves a folder into itself without a word: it would be gone, with all it holds
            const int n = (int)strlen(s.from);
            const DWORD start = GetTickCount();
            bool ok = false;
            SetLastError(0);
            if (n && Target(s, arg, path) && !((int)strlen(path) > n && path[n] == '\\' && Same(path, s.from, n)))
                do ok = MoveFileA(s.from, path) != 0; while (!ok && Again(s.from, start));
            const char* const why = Refused();
            if (ok) { InterlockedIncrement(&g_gone); DropPart(s.from); }
            Reply(s, ok ? "250 Renamed" : why);
            s.from[0] = 0;
        }
        else Reply(s, "502 Not implemented");
    }
}

static DWORD WINAPI SessionThread(LPVOID param)
{
    Session s;
    memset(&s, 0, sizeof(s));
    s.place = (int)param;
    s.ctl = g_place[s.place].socket;
    s.pasv = s.data = INVALID_SOCKET;
    s.cwd[0] = '/';
    int size = sizeof(s.peer);
    InterlockedIncrement(&g_clients);
    if (!getpeername(s.ctl, (sockaddr*)&s.peer, &size)) Serve(s);
    if (g_place[s.place].leave) Reply(s, "421 Idle, and another client needs the place");
    InterlockedDecrement(&g_clients);
    Close(s.pasv);
    Close(s.data);
    Close(s.ctl);
    if (s.buf) VirtualFree(s.buf, 0, MEM_RELEASE);
    return 0;
}

static bool Free(int i, DWORD ms)           // this place is
{
    if (g_thread[i] && WaitForSingleObject(g_thread[i], ms) == WAIT_OBJECT_0) {
        CloseHandle(g_thread[i]);
        g_thread[i] = NULL;
    }
    return !g_thread[i];
}

static DWORD WINAPI AcceptThread(LPVOID)
{
    while (!g_stop) {
        if (!Wait(g_listen, false, 1000)) continue;
        SOCKET s = accept(g_listen, NULL, NULL);
        if (s == INVALID_SOCKET) continue;
        int i = 0, oldest = -1;
        DWORD most = PLACE_MS;
        for (; i < SESSIONS; ++i) {
            if (Free(i, 0)) break;
            const DWORD idle = g_place[i].idle, ms = GetTickCount() - idle;
            if (idle && (int)ms >= (int)most) { most = ms; oldest = i; }
        }
        if (i == SESSIONS && oldest >= 0) {
            g_place[oldest].leave = true;
            if (Free(oldest, 2500)) i = oldest;     // a transfer at rest looks once a second
            else g_place[oldest].leave = false;     // it goes on: not to be thrown out when it is done
        }
        if (i < SESSIONS && Prepare(s))
        {
            static const DWORD core[SESSIONS] = { 2, 4, 3, 5 };
            g_place[i].socket = s;
            g_place[i].idle = 0;
            g_place[i].leave = false;
            g_thread[i] = CreateThread(NULL, 0x8000, SessionThread, (LPVOID)i, CREATE_SUSPENDED, NULL);
            if (g_thread[i]) { XSetThreadProcessor(g_thread[i], core[i]); ResumeThread(g_thread[i]); }
        }
        if (i == SESSIONS || !g_thread[i]) {
            SendAll(s, "421 Busy\r\n", 10);
            closesocket(s);
        }
    }
    return 0;
}

static void Drives(bool mount)
{
    for (int i = 0; i < DRIVES; ++i) {
        char name[24];
        Fmt(name, sizeof(name), "\\??\\%s", kDrive[i]);
        KSTR link, device;
        RtlInitAnsiString(&link, name);
        RtlInitAnsiString(&device, kDevice[i]);
        if (mount) {
            if (ObCreateSymbolicLink(&link, &device) >= 0) g_mounted |= 1 << i;
        } else if (g_mounted & (1 << i)) {
            ObDeleteSymbolicLink(&link);
            g_mounted &= ~(1 << i);
        }
    }
}

static DWORD Address(char* ip)              // "-" without one. Returns what xam says of it
{
    XNADDR address;
    memset(&address, 0, sizeof(address));
    const DWORD flags = XNetGetTitleXnAddr(&address);
    const BYTE* b = (const BYTE*)&address.ina.s_addr;
    strcpy(ip, "-");
    if (flags != XNET_GET_XNADDR_PENDING && address.ina.s_addr) Fmt(ip, 16, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return flags;
}
bool FtpMoved(const char* ip)               // the network has come, or the console has another address now
{
    char now[16];
    if (!g_net) return false;
    Address(now);
    return *now != '-' && strcmp(now, ip);
}
bool NetStart(char* ip)                     // ip is "-" without a network. false: nothing to end
{
    strcpy(ip, "-");
    XNetStartupParams params;
    memset(&params, 0, sizeof(params));
    params.cfgSizeOfStruct = sizeof(params);
    params.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    WSADATA wsa;
    if (XNetStartup(&params)) return false;
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) { XNetCleanup(); return false; }
    for (int i = 0; Address(ip) == XNET_GET_XNADDR_PENDING && i < 30; ++i) Sleep(100);
    return true;
}
void NetEnd()
{
    WSACleanup();
    XNetCleanup();
}

const char* FtpStart(char* ip)
{
    // FtpStop clears these. Still set, they belong to a dash that ended with the screen open: its handles are gone,
    // and may be somebody else's by now.
    g_accept = NULL;
    memset(g_thread, 0, sizeof(g_thread));
    g_listen = INVALID_SOCKET;
    g_net = false;
    g_mounted = 0;
    g_stop = 0;
    g_xferN = 0;
    memset(g_xfer, 0, sizeof(g_xfer));
    memset((void*)g_xferTaken, 0, sizeof(g_xferTaken));
    g_clients = 0;
    if (!NetStart(ip)) return "NETWORK ERROR";
    g_net = true;
    if (*ip == '-') return "NO NETWORK";
    strcpy(g_ip, ip);

    Drives(true);
    g_listen = NetSocket(true);
    sockaddr_in local;
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_port = htons(21);
    if (g_listen == INVALID_SOCKET || bind(g_listen, (sockaddr*)&local, sizeof(local)) || listen(g_listen, SESSIONS))
        return "PORT 21 IN USE";
    g_accept = CreateThread(NULL, 0x8000, AcceptThread, NULL, CREATE_SUSPENDED, NULL);
    if (g_accept) { XSetThreadProcessor(g_accept, 1); ResumeThread(g_accept); }
    return g_accept ? NULL : "THREAD ERROR";
}

static void Join(HANDLE& h)
{
    if (!h) return;
    WaitForSingleObject(h, INFINITE);
    CloseHandle(h);
    h = NULL;
}

void FtpStop()
{
    g_stop = 1;
    Join(g_accept);
    for (int i = 0; i < SESSIONS; ++i) Join(g_thread[i]);
    Close(g_listen);
    Drives(false);
    if (g_net) {
        NetEnd();
        g_net = false;
    }
}
