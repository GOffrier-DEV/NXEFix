// unity.xex, see unity.h. TLS is BearSSL (deps\lib360disc\deps\bearssl): one key exchange and one cipher, those the server has.
// Sent are the program's name, and the site's number for it to get the picture. Nothing about the console or its user.
#include <string.h>
#include "bearssl.h"
#ifndef UNITY_PC
#include <xtl.h>
#endif
#include "unity.h"
#define SITE "xboxunity.net"

// ---- TLS ----
// Let's Encrypt's root, ISRG Root X1: the one key the server's chain has to end at
#include "unity_root.inl"
struct Link { const UnityHost* host; int socket; };
struct Tls {
    br_ssl_client_context client;
    br_x509_minimal_context x509;
    br_sslio_context io;
    Link link;
    BYTE buffer[BR_SSL_BUFSIZE_MONO];
};
static int ReadLink(void* p, unsigned char* to, size_t n) { Link* l = (Link*)p; int r = l->host->read(l->socket, to, (int)n); return r > 0 ? r : -1; }
static int WriteLink(void* p, const unsigned char* from, size_t n) { Link* l = (Link*)p; int r = l->host->write(l->socket, from, (int)n); return r > 0 ? r : -1; }
// The clock of such a console is often years off: a certificate's dates don't count, its signatures and the name in it do
static int AnyTime(void*, uint32_t, uint32_t, uint32_t, uint32_t) { return 0; }
static void Prepare(Tls* t, const UnityHost* host, int socket)
{
    static const uint16_t kSuite[] = { BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256 };
    br_ssl_engine_context* e = &t->client.eng;
    br_ssl_client_zero(&t->client);
    br_ssl_engine_set_versions(e, BR_TLS12, BR_TLS12);
    br_ssl_engine_set_suites(e, kSuite, 1);
    br_ssl_engine_set_ec(e, &br_ec_c25519_i31);
    br_ssl_client_set_default_rsapub(&t->client);
    br_ssl_engine_set_rsavrfy(e, &br_rsa_i31_pkcs1_vrfy);
    br_ssl_engine_set_hash(e, br_sha256_ID, &br_sha256_vtable);
    br_ssl_engine_set_prf_sha256(e, &br_tls12_sha256_prf);
    br_ssl_engine_set_chapol(e, &br_sslrec_in_chapol_vtable, &br_sslrec_out_chapol_vtable);
    br_ssl_engine_set_chacha20(e, &br_chacha20_ct_run);
    br_ssl_engine_set_poly1305(e, &br_poly1305_ctmul32_run);
    br_x509_minimal_init(&t->x509, &br_sha256_vtable, kRoots, 1);
    br_x509_minimal_set_hash(&t->x509, br_sha256_ID, &br_sha256_vtable);
    br_x509_minimal_set_rsa(&t->x509, &br_rsa_i31_pkcs1_vrfy);
    br_x509_minimal_set_time_callback(&t->x509, NULL, AnyTime);
    br_ssl_engine_set_x509(e, &t->x509.vtable);
    br_ssl_engine_set_buffer(e, t->buffer, sizeof(t->buffer), 0);
    BYTE seed[32];
    host->random(seed, sizeof(seed));
    br_ssl_engine_inject_entropy(e, seed, sizeof(seed));
    t->link.host = host;
    t->link.socket = socket;
}
static char* Add(char* p, const char* s) { while (*s) *p++ = *s++; *p = 0; return p; }
// One question. Returns the answer's length without its header, cut at room; -1: none
static int Get(const UnityHost* host, const char* path, BYTE* to, int room)
{
    int got = -1, socket;
    Tls* t = (Tls*)host->alloc(sizeof(Tls));
    if (!t) return -1;
    if ((socket = host->open(SITE, 443)) != -1) {
        char ask[512];
        Prepare(t, host, socket);
        char* p = Add(Add(Add(ask, "GET "), path), " HTTP/1.0\r\nHost: " SITE "\r\nUser-Agent: NXEfix/1.0\r\n\r\n");      // 1.0: in one piece
        if (br_ssl_client_reset(&t->client, SITE, 0)) {
            br_sslio_init(&t->io, &t->client.eng, ReadLink, &t->link, WriteLink, &t->link);
            if (!br_sslio_write_all(&t->io, ask, p - ask) && !br_sslio_flush(&t->io)) {
                BYTE c;
                char status[13];
                int n = 0, lines = 0;
                while (lines < 2 && n < 0x4000 && br_sslio_read(&t->io, &c, 1) == 1) {
                    if (n < 12) status[n] = (char)c;
                    n++;
                    if (c == '\n') lines++; else if (c != '\r') lines = 0;
                }
                if (lines == 2 && n > 12 && !memcmp(status + 8, " 200", 4))
                    for (got = 0; got < room; got += n) if ((n = br_sslio_read(&t->io, to + got, room - got)) <= 0) break;
            }
        }
        host->close(socket);
    }
    host->free(t);
    return got;
}

// ---- names ----
static bool Digit(char c) { return c >= '0' && c <= '9'; }
static bool Letter(char c) { return (BYTE)((c | 32) - 'a') < 26 || (c & 0x80); }
// "XexMenu 2.0", "Snes360 v0.32 beta (Lantus)", "My_Tool-1.1" -> without the end that tells the version. to: 64
static void Bare(char* to, const char* name)
{
    int n = 0;
    for (; name[n] && n < 63 && name[n] != '(' && name[n] != '['; n++) {
        const char c = name[n] == '_' ? ' ' : name[n];
        if (n && (c == ' ' || c == '-')) {              // " 2.0", " v1", "-1.1": not " 360 .."
            const char* v = name + n + 1;
            if ((*v | 32) == 'v' && Digit(v[1])) break;
            const char* e = v;
            bool point = false;
            for (; Digit(*e) || (*e == '.' && Digit(e[1])); e++) point |= *e == '.';
            if (e > v && (point || !*e)) break;
        }
        to[n] = c;
    }
    while (n && (to[n - 1] == ' ' || to[n - 1] == '-')) n--;
    to[n] = 0;
}
static bool Same(const char* a, const char* b)          // letters and digits only
{
    for (;; a++, b++) {
        while (*a && !Letter(*a) && !Digit(*a)) a++;
        while (*b && !Letter(*b) && !Digit(*b)) b++;
        if (!*a || !*b) return !*a && !*b;
        if (*a != *b && ((*a | 32) != (*b | 32) || !Letter(*a))) return false;
    }
}
static DWORD Hex(const char* s, int digits)
{
    DWORD v = 0;
    for (; digits-- && *s; s++) v = v << 4 | (Digit(*s) ? *s - '0' : (*s | 32) - 'a' + 10);
    return v;
}
static const char* Field(const char* item, const char* end, const char* key)    // behind "key":"
{
    const int n = (int)strlen(key);
    for (const char* p = item; p + n < end; p++) if (!memcmp(p, key, n)) return p + n;
    return NULL;
}
static void Text(const char* s, const char* end, WCHAR* wide, char* plain)      // JSON's up to the "; both 64
{
    int n = 0;
    for (; s < end && *s != '"' && n < 63; n++) {
        WCHAR c = (BYTE)*s++;
        if (c == '\\' && s < end) {
            c = (BYTE)*s++;
            if (c == 'u' && s + 4 <= end) { c = (WCHAR)Hex(s, 4); s += 4; }
        }
        wide[n] = c < ' ' ? ' ' : c;
        plain[n] = c < 0x100 ? (char)c : '?';
    }
    wide[n] = 0;
    plain[n] = 0;
}
// The best of the answer's items. Only homebrew, and only under the same name: a wrong picture is worse than none
static int Best(const char* p, const char* end, const char* name, DWORD title, UnityHit* hit)
{
    int best = 0;
    char bare[64];
    Bare(bare, name);
    while ((p = Field(p, end, "\"TitleID\":\"")) != NULL) {
        const char* next = Field(p, end, "\"TitleID\":\"");
        const char* stop = next ? next - 1 : end;
        const char* type = Field(p, stop, "\"TitleType\":\"");
        const char* text = Field(p, stop, "\"Name\":\"");
        const char* own = Field(p, stop, "\"HBTitleID\":\"");
        if (type && text && end - type > 9 && !memcmp(type, "HomeBrew\"", 9)) {
            WCHAR wide[64];
            char plain[64], theirs[64];
            Text(text, stop, wide, plain);
            Bare(theirs, plain);
            int is = Same(plain, name) ? 4 : Same(theirs, bare) ? 2 : 0;
            if (is && title && own && Hex(own, 8) == title) is++;
            if (is > best) {
                best = is;
                hit->id = Hex(p, 8);
                memcpy(hit->name, wide, sizeof(wide));
            }
        }
        if (!next) break;
        p = next - 11;
    }
    return best;
}

#include "jpeg.inl"

extern "C" int UnityLookup(const UnityHost* host, const char* name, DWORD title, UnityHit* hit, BYTE* icon)
{
    if (host->version != UNITY_VERSION) return UNITY_BUSY;
    char bare[64], path[400];
    memset(hit, 0, sizeof(*hit));
    Bare(bare, name);
    if (strlen(bare) < 3) return UNITY_NONE;            // would find half of the site
    char* p = Add(path, "/Resources/Lib/TitleList.php?page=0&count=50&search=");
    for (const char* s = bare; *s; s++) {
        if (Digit(*s) || (Letter(*s) && !(*s & 0x80))) { *p++ = *s; continue; }
        *p++ = '%';
        *p++ = "0123456789ABCDEF"[(BYTE)*s >> 4];
        *p++ = "0123456789ABCDEF"[*s & 15];
    }
    Add(p, "&sort=0&direction=1&category=0&filter=0");
    int n = Get(host, path, icon, UNITY_ICON);
    if (n < 10 || memcmp(icon, "{\"Items\":", 9)) return UNITY_BUSY;       // an error page
    if (!Best((const char*)icon, (const char*)icon + n, name, title, hit)) return UNITY_NONE;
    if (!hit->id) return UNITY_FOUND;                   // the site has some without a number: no picture
    p = Add(path, "/Resources/Lib/Icon.php?tid=");
    for (int i = 28; i >= 0; i -= 4) *p++ = "0123456789ABCDEF"[hit->id >> i & 15];
    *p = 0;
    n = Get(host, path, icon, UNITY_ICON);
    if (n < 0) return UNITY_BUSY;
    // homebrew's are JPEGs. A PNG of 1736 bytes is the site's question mark for "no picture"
    const bool jpeg = n > 100 && icon[0] == 0xFF && icon[1] == 0xD8 && icon[n - 2] == 0xFF && icon[n - 1] == 0xD9;
    const bool png = n > 100 && n != 1736 && !memcmp(icon, "\x89PNG", 4) && !memcmp(icon + n - 8, "IEND", 4);
    hit->iconLength = n >= UNITY_ICON ? 0 : jpeg ? JpegToPng(host, icon, n) : png ? n : 0;
    return UNITY_FOUND;
}
#ifndef UNITY_PC
BOOL WINAPI DllMain(HANDLE, DWORD, LPVOID) { return TRUE; }
#endif
