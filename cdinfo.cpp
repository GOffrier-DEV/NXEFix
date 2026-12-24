// The names of the CD that plays: Now Playing shows album, artist and songs instead of "Track 01".
// Its timer (the only hook) looks at xam's CD source: a CD without names starts one thread, which takes them from the file of the last
// discs or asks db.cuetools.net, then musicbrainz.org, hands them to xam and ends. Nothing runs without a CD, and all memory but this
// code is taken for that time. The thread is the dash's: a game that starts ends it.
#include "plugin.h"
#include "music.h"                          // XamPut
#include "ripcd.h"
#include <winsockx.h>
#include <string.h>
#include <stddef.h>

extern "C" {
    BOOL MmIsAddressValid(void*);
    void* __cdecl malloc(size_t);           // codec/compat.cpp
    void __cdecl free(void*);
    void XeCryptSha(const void*, DWORD, const void*, DWORD, const void*, DWORD, BYTE* digest, DWORD size);
}
bool NetStart(char* ip);                    // ftp.cpp: these three
void NetEnd();
SOCKET NetSocket(bool local);

#define StockNames    ((int (*)(DWORD*))0x8187CF58)
#define Broadcast     ((void (*)(DWORD, DWORD))0x816A93C8)
#define SystemPages   ((char* (*)(DWORD, DWORD))0x816E69E0)
#define NAMES_CALL    0x8187DDD0
#define STUB          0x81A7F800            // behind music.cpp's, guide.cpp's and the library's: xam can't branch to the plugin
#define NOWTICK_AT    0x9223A6B8            // dash: Now Playing's timer calls 9223A3E8
#define NOWTICK_WAS   0x4BFFFD31
#define StockNowTick  ((int* (*)(DWORD*))0x9223A3E8)
#define ReaderMake    ((void (*)(DWORD*))0x819CDB68)        // xam's reader of a CD's table, 2820 bytes: 13 number of songs, 16.. their
#define ReaderOpen    ((int (*)(DWORD*))0x819CDF30)         // starts in frames, the 150 of the lead-in counted, and the end of the last. A data
#define ReaderClose   ((void (*)(DWORD*))0x819CE3C8)        // track behind the songs isn't in it, nor the 11400 frames before that
#define READER 2820

// ---- the names in xam ----
// xam asks a Microsoft server for the names of a CD, which is gone. The answer would go into an array of tag objects of its CD source,
// then a broadcast makes the player and the dash read them. The same is done here, on the same thread of xam's: it takes them when it
// looks at a new disc, and a wrong disc number makes it look again. The memory is the system's: xam may come after the dash has ended.
static Names* volatile g_names;
static Names* Take(Names* n) { return (Names*)InterlockedExchangePointer((void* volatile*)&g_names, n); }
static DWORD Size(DWORD tracks) { return sizeof(Names) + (tracks - 1) * sizeof(((Names*)0)->track[0]); }

static int NamesHook(DWORD* cd)
{
    Names* n = Take(NULL);
    const bool ok = n && n->disc == DISC && cd[53] && cd[54] == n->tracks + 1;
    if (ok) for (DWORD i = 0; i <= n->tracks; i++) {
        DWORD* tag = (DWORD*)(cd[53] + 452 * i);
        typedef void (*Set)(DWORD*, const WCHAR*, int);
        const Set* vt = (const Set*)*tag;
        vt[10](tag, i ? n->track[i - 1].title : n->album, NAME);
        vt[13](tag, i && n->track[i - 1].artist[0] ? n->track[i - 1].artist : n->artist, NAME);
        if (!i) continue;
        vt[15](tag, n->album, NAME);
        vt[14](tag, n->artist, NAME);
    }
    free(n);
    if (!ok) return StockNames(cd);
    cd[55] = 1;
    Broadcast(0x8A000008, 0);
    return 1;
}
static bool XamReady()                      // the hook is in, or goes in now
{
    static int is;                          // 1 yes, 2 no
    if (is) return is == 1;
    is = 2;
    static const XamHook kNames = { NAMES_CALL, 0x4BFFF189, (void*)NamesHook };
    if (!MmIsAddressValid((void*)STUB) || *CD != CD_VT || !XamHooks(&kNames, 1, STUB)) return false;
    is = 1;
    return true;
}
bool CdNamesPending() { return g_names != NULL; }
bool CdNames(const Names* names)            // takes a copy
{
    if (!XamReady()) return false;
    const DWORD size = Size(names->tracks);
    char* p = SystemPages(size + 16, 0xA08C8014);
    if (!p) return false;
    *(DWORD*)p = size;                      // as malloc() does: free() takes it
    memcpy(p + 16, names, size);
    free(Take((Names*)(p + 16)));
    CD[50] = ~DISC;
    return true;
}

// ---- one lookup ----
#define KEEP 8                              // discs in the file: newest first, each {key, Names}
#define MOST 0x20000                        // of the file
struct Key { DWORD a, b, sum; };             // sum: of the names
struct Job {
    DWORD* reader;
    DWORD songs;
    Key key;
    bool over, whole;                       // the connection; the answer came to its end
    SOCKET socket;
    int at, got;                            // of buffer
    char id[29];
    char tag[24], text[256];                // the parser's: name of the tag ("/x" at an end), text before it or an attribute's value
    int length;
    bool medium, match, track, named;       // where MusicBrainz' answer is
    bool guess;                             // CUETools': another disc that is only like this one
    WCHAR* credit;                          // the artists being read go here
    WCHAR join[16];                         // " & "
    char buffer[2048];
    DWORD next;                             // song the next name is for
    DWORD start, room;                      // the search may take room ms from start on
    Names names;                            // last: 99 songs
};
#define JOB (sizeof(Job) + 98 * sizeof(((Names*)0)->track[0]))

static bool Gone(const Job& j) { return j.names.disc != DISC; }
static bool Late(const Job& j) { return Gone(j) || GetTickCount() - j.start >= j.room; }       // for the net: a server may drip for ever

static int Next(Job& j)                     // one byte of the answer, -1 at its end
{
    if (j.at == j.got) {
        if (j.over || Late(j) || (j.got = recv(j.socket, j.buffer, sizeof(j.buffer), 0)) <= 0) { j.over = true; j.at = j.got = 0; return -1; }
        j.at = 0;
    }
    return (BYTE)j.buffer[j.at++];
}
static void Put(Job& j, int c) { if (j.length < (int)sizeof(j.text) - 1) j.text[j.length++] = (char)c; }
static void Entity(Job& j)                  // behind &
{
    static const struct { char name[5]; char is; } kNames[] = { { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' } };
    char s[12];
    int n = 0, c;
    while ((c = Next(j)) > 0 && c != ';' && n < 11) s[n++] = (char)c;
    s[n] = 0;
    if (s[0] != '#') {
        for (int i = 0; i < 5; i++) if (!strcmp(s, kNames[i].name)) Put(j, kNames[i].is);
        return;
    }
    const bool hex = (s[1] | 32) == 'x';
    DWORD v = 0;
    for (const char* p = s + 1 + hex; *p; p++) v = v * (hex ? 16 : 10) + (*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10);
    if (!v || v > 0x10FFFF || v >> 11 == 0x1B) return;      // no sign
    if (v < 0x80) { Put(j, v); return; }
    if (v >= 0x10000) { Put(j, 0xF0 | (v >> 18)); Put(j, 0x80 | ((v >> 12) & 63)); }
    else if (v >= 0x800) Put(j, 0xE0 | (v >> 12));
    else { Put(j, 0xC0 | (v >> 6)); Put(j, 0x80 | (v & 63)); return; }
    Put(j, 0x80 | ((v >> 6) & 63));
    Put(j, 0x80 | (v & 63));
}
static bool Text(Job& j, int end)           // up to end, into text
{
    int c;
    j.length = 0;
    while ((c = Next(j)) >= 0 && c != end) if (c == '&') Entity(j); else Put(j, c);
    j.text[j.length] = 0;
    return c == end;
}
static void Append(WCHAR* to, int room, const WCHAR* w)
{
    int n = 0;
    while (to[n]) n++;
    while (n < room - 1 && *w) to[n++] = *w++;
    if (*w && n && (to[n - 1] & 0xFC00) == 0xD800) n--;     // half a sign
    to[n] = 0;
}
static void AppendText(const Job& j, WCHAR* to, int room = NAME)
{
    WCHAR w[sizeof(j.text)], *out = w;
    if (!to) return;
    for (const BYTE* p = (const BYTE*)j.text; *p; ) {       // UTF-8
        DWORD c = *p++;
        if (c >= 0x80) {
            int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
            if (!more) continue;
            c &= 0x3F >> more;
            for (; more && (*p & 0xC0) == 0x80; more--) c = c << 6 | (*p++ & 63);
            if (more) continue;             // cut off
            if (c >= 0x10000) { *out++ = (WCHAR)(0xD7C0 + (c >> 10)); c = 0xDC00 | (c & 0x3FF); }
        }
        *out++ = (WCHAR)c;
    }
    *out = 0;
    Append(to, room, w);
}
static bool Is(const char* a, const char* b) { return !strcmp(a, b); }
static WCHAR* Empty(WCHAR* to) { return to && !*to ? to : NULL; }       // the first name for something counts
static WCHAR* Song(Job& j, bool artist)     // where a name of the current song goes, if it has none yet
{
    return j.next >= j.songs ? NULL : Empty(artist ? j.names.track[j.next].artist : j.names.track[j.next].title);
}
static void Clear(Job& j)                   // for the next release
{
    j.next = 0;
    j.medium = j.match = j.track = j.guess = false;
    j.credit = NULL;
    memset(j.names.album, 0, Size(j.songs) - offsetof(Names, album));
}
static void Attribute(Job& j, const char* name)
{
    // CUETools: <metadata album= artist=> <track name= artist=/>. Without this very disc it sends similar ones with a relevance of 0 to 99.
    // For 12 songs that is another pressing (74: each song a second off), but up to 4 songs always find a stranger's (99 for a single)
    if (Is(name, "relevance")) j.guess = j.songs < 5 || j.length < 2 || (j.length == 2 && j.text[0] < '5');
    else if (Is(j.tag, "metadata")) AppendText(j, Is(name, "album") ? Empty(j.names.album) : Is(name, "artist") ? Empty(j.names.artist) : NULL);
    else if (Is(j.tag, "track")) AppendText(j, Is(name, "name") ? Song(j, false) : Is(name, "artist") ? Song(j, true) : NULL);
    // MusicBrainz: <disc id=> <name-credit joinphrase=>
    else if (Is(j.tag, "disc")) { if (j.medium && Is(name, "id") && Is(j.text, j.id)) j.match = true; }
    else if (Is(j.tag, "name-credit") && Is(name, "joinphrase")) AppendText(j, j.join, 16);
}
static void Start(Job& j)                   // MusicBrainz: <release><title/><artist-credit/><medium><disc/><track>..
{
    if (Is(j.tag, "release")) Clear(j);
    else if (Is(j.tag, "medium")) { j.medium = true; j.match = false; j.next = 0; }
    else if (Is(j.tag, "data-track-list")) j.match = false;         // CD Extra: not among the disc's songs
    else if (Is(j.tag, "track")) j.track = true;
    else if (Is(j.tag, "artist-credit")) j.credit = !j.track ? j.medium ? NULL : Empty(j.names.artist) : j.match ? Song(j, true) : NULL;
    else if (Is(j.tag, "name-credit")) { j.named = false; j.join[0] = 0; }
}
static void End(Job& j)                     // with the text before it
{
    const char* t = j.tag + 1;
    if (Is(t, "title")) AppendText(j, !j.track ? j.medium ? NULL : Empty(j.names.album) : j.match ? Song(j, false) : NULL);
    else if (Is(t, "name")) { if (!j.named) AppendText(j, j.credit); j.named = true; }      // "credited as" is before the artist's own
    else if (Is(t, "name-credit")) { if (j.credit) Append(j.credit, NAME, j.join); }
    else if (Is(t, "artist-credit")) j.credit = NULL;
    else if (Is(t, "track")) { j.track = false; j.next += j.match; }
}
// Reads an answer up to the first release with as many songs as the disc. The two have different tags, but for <track>
static bool Parse(Job& j, bool cuetools)
{
    Clear(j);
    j.whole = false;
    while (Text(j, '<')) {
        int c, n = 0;
        while ((c = Next(j)) > ' ' && c != '>' && (c != '/' || !n)) if (n < sizeof(j.tag) - 1) j.tag[n++] = (char)c;
        j.tag[n] = 0;
        if (j.tag[0] == '/') {
            if (!cuetools) End(j);
            j.whole = Is(j.tag, cuetools ? "/ctdb" : "/metadata");
            if (j.next == j.songs && j.names.album[0] && !j.guess && Is(j.tag, cuetools ? "/metadata" : "/medium")) return true;
        } else if (!cuetools) Start(j);
        else if (Is(j.tag, "metadata")) Clear(j);
        while (c >= 0 && c != '>') {        // the attributes
            char name[16];
            n = 0;
            while ((c = Next(j)) >= 0 && c != '=' && c != '>') if (c > ' ' && n < sizeof(name) - 1) name[n++] = (char)c;
            name[n] = 0;
            if (c != '=') { if (Is(name, "/") && Is(j.tag, "ctdb")) j.whole = true; break; }        // it holds nothing
            if (!Text(j, Next(j))) return false;    // in " or '
            Attribute(j, name);
        }
        if (cuetools && Is(j.tag, "track") && !Song(j, false)) j.next++;    // one without a title: not this release
    }
    return false;
}

// ---- the questions ----
static char* Add(char* p, const char* s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char* AddHex(char* p, DWORD v, int digits) { while (digits--) *p++ = "0123456789ABCDEF"[(v >> digits * 4) & 15]; return p; }
static char* AddNumber(char* p, DWORD v)
{
    char d[11];
    int i = 10;
    d[10] = 0;
    do d[--i] = (char)('0' + v % 10); while (v /= 10);
    return Add(p, d + i);
}
static void DiscId(Job& j)                  // MusicBrainz': SHA-1 of the table as text, in its own base 64
{
    char* p = AddHex(AddHex(j.buffer, 1, 2), j.songs, 2);
    p = AddHex(p, j.reader[16 + j.songs], 8);
    for (DWORD i = 0; i < 99; i++) p = AddHex(p, i < j.songs ? j.reader[16 + i] : 0, 8);
    BYTE sha[21];
    XeCryptSha(j.buffer, p - j.buffer, NULL, 0, NULL, 0, sha, 20);
    sha[20] = 0;
    for (int i = 0, k = 0; i < 21; i += 3, k += 4) {
        const DWORD v = (sha[i] << 16) | (sha[i + 1] << 8) | sha[i + 2];
        for (int n = 0; n < 4; n++) j.id[k + n] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._"[(v >> (18 - 6 * n)) & 63];
    }
    j.id[27] = '-';
    j.id[28] = 0;
}
int NetOpen(const char* host, WORD port, bool (*stop)(const void*), const void* what)       // a socket that waits 10 s for data, or -1. Also for homebrew.inl
{
    XNDNS* dns = NULL;
    if (XNetDnsLookup(host, NULL, &dns) || !dns) return -1;
    for (int i = 0; dns->iStatus == WSAEINPROGRESS && i < 80 && !stop(what); i++) Sleep(100);
    sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    const bool found = !dns->iStatus && dns->cina;
    if (found) to.sin_addr = dns->aina[0];
    XNetDnsRelease(dns);
    SOCKET s;
    if (!found || (s = NetSocket(false)) == INVALID_SOCKET) return -1;
    u_long blocking = 0;
    DWORD ms = 10000, start = GetTickCount();
    sockaddr_in peer;
    int size = sizeof(peer);
    connect(s, (sockaddr*)&to, sizeof(to));
    while (getpeername(s, (sockaddr*)&peer, &size)) {        // there is one when it is connected
        if (stop(what) || GetTickCount() - start > 5000) { closesocket(s); return -1; }
        Sleep(50);
        size = sizeof(peer);
    }
    if (!ioctlsocket(s, FIONBIO, &blocking) && !setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof(ms))) return (int)s;
    closesocket(s);
    return -1;
}
int NetRead(int socket, void* to, int size) { return recv((SOCKET)socket, (char*)to, size, 0); }
int NetWrite(int socket, const void* from, int size) { return send((SOCKET)socket, (const char*)from, size, 0); }
void NetClose(int socket) { closesocket((SOCKET)socket); }
void NetRandom(void* to, DWORD size) { XNetRandom((BYTE*)to, size); }
static bool JobLate(const void* j) { return Late(*(const Job*)j); }
static bool Connect(Job& j, const char* host) { return (j.socket = (SOCKET)NetOpen(host, 80, JobLate, &j)) != INVALID_SOCKET; }
enum Answer { FOUND, NONE, BUSY };          // BUSY: or not to be reached
static Answer Ask(Job& j, bool cuetools)
{
    const char* host = cuetools ? "db.cuetools.net" : "musicbrainz.org";
    Answer answer = BUSY;
    j.at = j.got = 0;
    j.over = false;
    j.socket = INVALID_SOCKET;
    if (Connect(j, host)) {
        char* p = Add(j.buffer, cuetools ? "GET /lookup2.php?version=3&ctdb=0&fuzzy=0&metadata=fast&toc=" : "GET /ws/2/discid/");
        if (cuetools) for (DWORD i = 0; i <= j.songs; i++) {
            if (i) *p++ = ':';
            p = AddNumber(p, j.reader[16 + i] - 150);
        } else p = Add(Add(p, j.id), "?inc=artist-credits+recordings");
        p = Add(Add(Add(p, " HTTP/1.0\r\nHost: "), host), "\r\nUser-Agent: NXEfix/1.0\r\n\r\n");      // 1.0: the answer comes in one piece
        const int size = p - j.buffer;
        if (send(j.socket, j.buffer, size, 0) == size && Text(j, ' ') && Text(j, ' ')) {       // HTTP/1.1 200 OK
            const bool ok = Is(j.text, "200");
            if (Is(j.text, "404")) answer = NONE;
            int c = 0, lines = 0;
            while (ok && lines < 2 && (c = Next(j)) >= 0) if (c == '\n') lines++; else if (c != '\r') lines = 0;
            if (ok && c >= 0) answer = Parse(j, cuetools) ? FOUND : j.whole ? NONE : BUSY;
        }
    }
    if (j.socket != INVALID_SOCKET) closesocket(j.socket);
    LogNotify(0xEB000001, cuetools, answer);
    return answer;
}
static Answer Search(Job& j)
{
    char ip[16];
    Answer answer = BUSY;
    if (!NetStart(ip)) return BUSY;
    j.start = GetTickCount();
    j.room = 30000;
    if (*ip != '-' && (answer = Ask(j, true)) != FOUND) {
        const Answer first = answer;
        DiscId(j);
        j.room = 60000;                                 // for both together
        for (int pause = 1000; (answer = Ask(j, false)) == BUSY && pause < 8000 && !Late(j); pause *= 2) Sleep(pause);   // "currently busy"
        if (answer == NONE) answer = first;             // the other one may know it
    }
    NetEnd();
    return answer;
}

// ---- the last discs ----
static DWORD Sum(const Key& k, const Names& n)
{
    DWORD sum = k.a ^ ~k.b;                 // ~: not the entries from when strangers' names were taken
    for (const WCHAR *p = n.album, *end = (const WCHAR*)((const BYTE*)&n + Size(n.tracks)); p < end; p++) sum = (sum ^ *p) * 16777619;
    return sum;
}
static bool File(Job& j, bool save)         // finds this one, or puts it in front
{
    const char* const name = "PrsmM:\\NXEfix\\cdinfo.dat";
    const DWORD own = sizeof(Key) + Size(j.songs);
    DWORD size = 0;
    bool found = false;
    char* data = (char*)malloc(own + MOST);
    if (!data) return false;
    char* old = data + own;
    HANDLE f = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        if (!ReadFile(f, old, MOST, &size, NULL)) size = 0;
        CloseHandle(f);
    }
    char* to = old;                         // the ones that stay move together
    int kept = 1;
    for (DWORD at = 0; at + sizeof(Key) + sizeof(Names) <= size && !found; ) {
        const Key key = *(const Key*)(old + at);
        const Names* n = (const Names*)(old + at + sizeof(Key));
        const DWORD one = sizeof(Key) + Size(n->tracks);
        if (n->tracks - 1 >= 99 || at + one > size || key.sum != Sum(key, *n)) break;      // not whole
        const bool same = n->tracks == j.songs && key.a == j.key.a && key.b == j.key.b;
        if (same && !save) {
            const DWORD disc = j.names.disc;
            memcpy(&j.names, n, Size(j.songs));
            j.names.disc = disc;
            found = true;
        } else if (!same && kept < KEEP) { memmove(to, old + at, one); to += one; kept++; }
        at += one;
    }
    if (save && (f = CreateFileA(name, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL)) != INVALID_HANDLE_VALUE) {   // over the old one: its room is there on a full disk
        j.key.sum = Sum(j.key, j.names);
        *(Key*)data = j.key;
        memcpy(data + sizeof(Key), &j.names, Size(j.songs));
        if (WriteFile(f, data, to - data, &size, NULL)) SetEndOfFile(f);
        CloseHandle(f);
    }
    free(data);
    return found;
}

// ---- the thread ----
static volatile bool g_running;
static volatile int g_tries;                // left for this disc
static volatile DWORD g_next;               // not before this time
static DWORD g_disc;                        // the one they are for, + 1

static bool ReadTable(Job& j)
{
    ReaderMake(j.reader);
    const bool ok = ReaderOpen(j.reader) >= 0 && (j.songs = j.reader[13]) - 1 < 99;
    j.names.tracks = j.songs;
    j.key.a = 2166136261u;
    j.key.b = 5381;
    if (ok) for (DWORD i = 0; i <= j.songs; i++) {
        const DWORD v = j.reader[16 + i];
        j.key.a = (j.key.a ^ v) * 16777619;
        j.key.b = j.key.b * 33 + v;
    }
    return ok;
}
static DWORD WINAPI InfoThread(LPVOID)
{
    Job* j = (Job*)malloc(JOB + READER);
    if (j) {
        memset(j, 0, JOB + READER);
        j->names.disc = DISC;
        j->reader = (DWORD*)((BYTE*)j + JOB);
        MusicScanLink();
        const bool ok = ReadTable(*j);
        bool known = ok && File(*j, false);
        if (ok && !known) {
            const Answer answer = Search(*j);
            if (answer != BUSY) g_tries = 0;
            if (answer == FOUND) { known = true; File(*j, true); }
        }
        ReaderClose(j->reader);
        LogNotify(0xEB000000, ok ? j->songs : 0, known);
        if (known && !Gone(*j)) {
            g_tries = 0;
            CdNames(&j->names);
            for (int i = 0; i < 30 && g_names && !Gone(*j); i++) { Sleep(100); if (g_names) CD[50] = ~DISC; }     // it may have been writing there itself
        }
        free(j);
    }
    g_next = GetTickCount() + (60000 >> g_tries);       // 4, 7, 15, 30 s: until the network is there
    g_running = false;
    return 0;
}
static int* NowPlayingHook(DWORD* s)        // the page's timer
{
    int* r = StockNowTick(s);
    if (s[50082] != 1 || g_running || *CD != CD_VT || CD[44] != 5 || CD[55]) return r;       // it plays no CD, or has its names
    if (g_disc != DISC + 1) { g_disc = DISC + 1; g_tries = 5; g_next = GetTickCount(); }
    if (!g_tries || (int)(GetTickCount() - g_next) < 0) return r;
    DWORD id;
    HANDLE t = CreateThread(NULL, 0x10000, InfoThread, NULL, CREATE_SUSPENDED, &id);
    if (!t) return r;                       // no memory just now: that was no try
    g_tries--;
    g_running = true;
    XSetThreadProcessor(t, 3);              // not where the dash draws
    ResumeThread(t);
    CloseHandle(t);
    return r;
}
void CdInfoDash()                           // the dash has just been loaded: the thread of the last one is gone
{
    g_running = false;
    g_disc = 0;
    if (*(const DWORD*)NOWTICK_AT != NOWTICK_WAS) { LogNotify(0xEA000002, NOWTICK_AT, 0); return; }
    XamPut(NOWTICK_AT, 0x48000001 | (((DWORD)NowPlayingHook - NOWTICK_AT) & 0x03FFFFFC));
}
