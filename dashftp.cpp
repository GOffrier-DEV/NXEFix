// Adds an "FTP Server" tile after Settings on the 9199 dash's My Xbox channel and draws its still screen.
#include "plugin.h"
#include "games.h"
#include <ppcintrinsics.h>
#include "ftpicon.h"
// Satisfies the float reference ourselves: libcmt's would drag its float formatting and heap into the plugin.
extern "C" int _fltused = 0x9875;

extern "C" {
    BOOL MmIsAddressValid(void*);
    DWORD MmQueryAddressProtect(void*);
    void MmSetAddressProtect(void*, DWORD, DWORD);
    LONG KeDelayExecutionThread(int, int, LARGE_INTEGER*);
    void XamResetInactivity();
    BOOL XamIsUIActive();
    int KeGetCurrentProcessType();
    DWORD ExCreateThread(HANDLE*, DWORD, DWORD*, void*, LPTHREAD_START_ROUTINE, void*, DWORD);
}

// ---- dash.xex 9199 functions ----
typedef int (*ScenePathFn)(const wchar_t*, const wchar_t*, WCHAR*, int, WCHAR*, int, int*);
typedef int (*SlotImagesFn)(BYTE*, const wchar_t*, const wchar_t*);
typedef int (*TextureFn)(const wchar_t*, int);
typedef int (*CommandFn)(int, int, const wchar_t**, int);

#define DashScenePath   ((ScenePathFn)0x922D29F0)
#define DashSlotImages  ((SlotImagesFn)0x922E2468)
#define DashTexture     ((TextureFn)0x9220AA60)
#define DashCommand     ((CommandFn)0x922D3738)

#define CHANNEL      ((char*)0x9297B335)     // xbox360channel.xml in the dash's resources
#define CHANNEL_SIZE 6254

// The screen is one still frame drawn with the dash's statically linked XUI.
typedef int (*LocatorFn)(int, const wchar_t*, const wchar_t*, WCHAR*, int);
typedef int (*DcFn)(void*);
typedef int (*BeginFn)(void*, DWORD);
typedef int (*PresentFn)(void*, int, int, int);
typedef int (*FontFn)(const wchar_t*, float, DWORD, DWORD, void**);
typedef int (*SelectFontFn)(void*, void*);
typedef int (*TextFn)(void*, const wchar_t*, int, DWORD, int, float*, float);   // XuiDrawTextEx
typedef int (*ColorFn)(void*, DWORD);
typedef int (*BrushFn)(const wchar_t*, BYTE**);
typedef int (*SolidFn)(DWORD, BYTE**);
typedef int (*SelectFn)(void*, BYTE*);
typedef int (*FillFn)(void*, float*);
#define DashDC           (*(void**)0x928099F4)     // the dash's own render DC
#define DashLocator      ((LocatorFn)0x921F4EB0)
#define XuiBegin         ((BeginFn)0x921BFCE0)
#define XuiEnd           ((DcFn)0x921BFD08)
#define XuiPresent       ((PresentFn)0x921BFD70)
#define XuiFont          ((FontFn)0x921C7E58)
#define XuiFontSelect    ((SelectFontFn)0x921C0170)
#define XuiFontRelease   ((DcFn)0x921C7648)
#define XuiText          ((TextFn)0x921C9288)
#define XuiColor         ((ColorFn)0x921C0478)
#define XuiSolidBrush    ((SolidFn)0x921C27B0)
#define XuiTextureBrush  ((BrushFn)0x921C2850)
#define XuiSelect        ((SelectFn)0x921C2788)
#define XuiFill          ((FillFn)0x921C0198)
#define XuiSetTransform  ((FillFn)0x921C0080)
#define XuiBrushDestroy  ((DcFn)0x921C02C0)

static void Widen(WCHAR* out, const char* in, int chars)
{
    while (chars > 1 && *in) { *out++ = (BYTE)*in++; chars--; }
    *out = 0;
}

// Identity plus a translation, replacing whatever the dash's last element left in the context.
static void MoveTo(void* dc, float x, float y)
{
    float m[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, x,y,0,1 };
    XuiSetTransform(dc, m);
}

// The dash lays text out from y = 0 and only clips against the rectangle, so position it with the transform.
// width < 0: it ends there, flush right.
static void Line(void* dc, float x, float y, const wchar_t* text, float width)
{
    float rect[4] = { 0.0f, 0.0f, __fabs(width), 140.0f };
    MoveTo(dc, x, y);
    XuiText(dc, text, -1, width < 0.0f ? 0x4230 : 0x4030, 0, rect, 0.0f);       // one line, "..." where it is too long
}

static DWORD Fade(DWORD argb, float a) { return ((DWORD)((argb >> 24) * a) << 24) | (argb & 0xFFFFFF); }

// Text with the dash's soft drop shadow: a dark copy one pixel and a half down and right, then the real thing.
static void Shadowed(void* dc, float x, float y, const wchar_t* text, DWORD argb, float a, float width = 640.0f)
{
    XuiColor(dc, Fade(0xA0000000, a));
    Line(dc, x + 1.5f, y + 1.5f, text, width);
    XuiColor(dc, argb);
    Line(dc, x, y, text, width);
}

static BYTE* Load(const wchar_t* archive, const wchar_t* name)     // a picture from one of the dash's archives, as a brush
{
    WCHAR locator[64];
    BYTE* brush = 0;
    if (!DashLocator(0, archive, name, locator, 64) || XuiTextureBrush(locator, &brush) < 0)
        return 0;
    return brush;
}

// The brush matrix at +0x18 maps screen positions to UVs. The DC keeps a bare pointer to the selected brush.
static void Place(void* dc, BYTE* brush, float x, float y, float w, float h, DWORD tint)
{
    if (!brush)
        return;
    float* m = (float*)(brush + 0x18);
    memset(m, 0, 64);
    m[0] = 1.0f / w; m[3] = -x / w;
    m[5] = 1.0f / h; m[7] = -y / h;
    m[10] = m[15] = 1.0f;
    float rect[4] = { x, y, x + w, y + h };
    XuiColor(dc, tint);
    XuiSelect(dc, brush);
    XuiFill(dc, rect);
}

// One solid brush, recoloured for each rectangle (its colour is the ARGB dword at +12).
static void Box(void* dc, BYTE* brush, DWORD argb, float x, float y, float w, float h)
{
    float rect[4] = { x, y, x + w, y + h };
    *(DWORD*)(brush + 12) = argb;
    XuiColor(dc, 0xFFFFFFFF);
    XuiSelect(dc, brush);
    XuiFill(dc, rect);
}

static float Tri(DWORD t, DWORD period)     // 0 -> 1 -> 0 over one period
{
    const float p = (float)(t % period) / (float)period;
    return p < 0.5f ? p * 2.0f : 2.0f - p * 2.0f;
}

static void IntText(WCHAR*& p, DWORD v)
{
    WCHAR d[10];
    int n = 0;
    do { d[n++] = (WCHAR)(L'0' + v % 10); v /= 10; } while (v);
    while (n) *p++ = d[--n];
}

typedef int (*RunFrameFn)(void*, double);
typedef int (*SetupFn)(void*, void*, void*, int, int);
typedef int (*RenderSceneFn)(void*, void*);
#define DashModule      ((void*)0x92800DF8)
#define DashRunFrame    ((RunFrameFn)0x9213FAA8)
#define DashRenderSetup ((SetupFn)0x92315CE0)
#define DashRenderScene ((RenderSceneFn)0x9217FD40)     // sends the render message down the whole tree

static BYTE* Object(void* h) { return ((BYTE* (*)(void*, void*))0x921D9F40)(h, *(void**)0x92807010); }     // an element's, NULL when it is gone
static bool NameIs(const WCHAR* w, const char* n) { if (!w) return false; while (*n) if (*w++ != (WCHAR)*n++) return false; return !*w; }
static void* FindByName(void* h, const char* name, int depth)
{
    if (!h || depth > 6) return 0;
    BYTE* o = Object(h);
    if (!o) return 0;
    if (NameIs(*(const WCHAR**)(o + 4), name)) return h;
    for (DWORD* n = *(DWORD**)(o + 28); n; n = (DWORD*)n[9])
        if (void* r = FindByName((void*)*n, name, depth + 1)) return r;
    return 0;
}

typedef int (*SetPosFn)(void*, float*);
static void* g_hid[64]; static int g_nhid;
static void* SceneRoot() { BYTE* m = (BYTE*)DashModule; void* r = *(void**)(m + 76); return r ? r : *(void**)(m + 8); }
// Park the dash's foreground layers off screen so only the backdrop shows; Unhide puts them back.
static void Park(void* h)
{
    BYTE* o = Object(h);
    if (!o || *(float*)(o + 44) >= 4000.0f) return;     // gone, or already parked
    int i = 0;
    while (i < g_nhid && g_hid[i] != h) i++;
    if (i == 64) return;
    float p[3] = { *(float*)(o + 44) + 5000.0f, *(float*)(o + 48), *(float*)(o + 52) };
    ((SetPosFn)0x92189cb8)(h, p);
    g_hid[i] = h;
    if (i == g_nhid) g_nhid++;
}
static void Hide()                          // again and again: a page of Live's that arrives meanwhile brings new layers
{
    static const char* const names[] = { "ChannelLayer", "AnchorLayer", "XuiScene1", "Legend" };
    for (int i = 0; i < 4; i++) if (void* h = FindByName(SceneRoot(), names[i], 0)) Park(h);
    if (void* hp = FindByName(SceneRoot(), "HomePageScene1", 0))
    {
        BYTE* o = Object(hp);
        if (o) for (DWORD* n = *(DWORD**)(o + 28); n; n = (DWORD*)n[9])
        {
            BYTE* c = Object((void*)*n);
            if (c && NameIs(*(const WCHAR**)(c + 4), "__PanelScene__")) Park((void*)*n);
        }
    }
}

static void Unhide()
{
    // Only x is shifted back, so a y/z the dash animated meanwhile is kept.
    for (int i = 0; i < g_nhid; i++) {
        BYTE* o = Object(g_hid[i]);
        if (!o || *(float*)(o + 44) < 4000.0f) continue;        // gone, or the dash has placed it itself
        float p[3] = { *(float*)(o + 44) - 5000.0f, *(float*)(o + 48), *(float*)(o + 52) };
        ((SetPosFn)0x92189cb8)(g_hid[i], p);
    }
    g_nhid = 0;
}

static BYTE* bLegend;
static BYTE* iconBrush;
static const float kCx[4] = { 0.0f, 250.0f, 370.0f, 520.0f };
static void* bigFont;

static void Cat(WCHAR*& p, const wchar_t* text) { while (*text) *p++ = *text++; *p = 0; }

static void SizeText(WCHAR*& p, ULONGLONG bytes)
{
    if (bytes < 1048576) {
        IntText(p, (DWORD)(bytes / 1024));
        Cat(p, L" KB");
    } else {
        const DWORD tenths = (DWORD)(bytes * 10 / 1048576);
        IntText(p, tenths / 10);
        *p++ = L'.';
        *p++ = (WCHAR)(L'0' + tenths % 10);
        Cat(p, L" MB");
    }
}

static void FileName(WCHAR*& p, const char* s)          // UTF-8, or Latin-1 where it isn't
{
    while (*s) {
        DWORD c = (BYTE)*s++;
        int more = c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 0;
        if (more && (s[0] & 0xC0) == 0x80 && (more == 1 || (s[1] & 0xC0) == 0x80))
            for (c &= more == 1 ? 31 : 15; more--; ) c = c << 6 | (*s++ & 63);
        *p++ = (WCHAR)c;
    }
    *p = 0;
}

// rate is in tenths of a megabyte per second, or 0 when idle. The dash's own scene is the backdrop.
static void Frame(void* title, void* body, const char* ip, const char* error, float a, DWORD t, DWORD rate, float ms)
{
    void* dc = DashDC;
    if (!dc)
        return;
    DashRunFrame(DashModule, (double)ms);
    int* external = (int*)((BYTE*)dc + 240);
    const int wasExternal = *external;
    *external = 0;
    if (XuiBegin(dc, 0xFF000000) >= 0)
    {
        BYTE ctx[32], ctx2[32];
        DashRenderSetup(ctx, ctx2, dc, -1, 1);
        DashRenderScene(SceneRoot(), ctx);
        BYTE* solid = 0;
        XuiSolidBrush(0xFF000000, &solid);
        MoveTo(dc, 0.0f, 0.0f);
        const float dx = (1.0f - a) * 180.0f;       // the tile glides in from the right, the panel follows
        const float PX = 420.0f, PW = 740.0f, PY = 140.0f, TX = 110.0f - dx * 0.6f, TY = 200.0f;
        FtpXfer recent[FTP_RECENT];
        int count = error ? 0 : FtpRecent(recent);
        // while nothing moves the unfinished ones are left out: the screen goes back to its waiting state
        for (int i = 0, k = 0, n = count; i < n; i++)
            if (recent[i].done || rate) recent[k++] = recent[i]; else count--;
        const float X = PX + 28.0f + dx * 0.4f, BW = PW - 56.0f, BY = PY + 200.0f, BH = 20.0f;
        if (solid)
        {
            // hero tile: a dark square like the panel, with the dash's icon in it
            Box(dc, solid, Fade(0xC0000000, a), TX, TY, 220.0f, 220.0f);
            Box(dc, solid, Fade(0x30FFFFFF, a), TX, TY, 220.0f, 1.0f);
            Box(dc, solid, Fade(0xFF6BBE2E, a), TX, TY - 6.0f, 220.0f, 3.0f);
            // panel
            Box(dc, solid, Fade(0xC0000000, a), PX + dx * 0.4f, PY, PW, error ? 90.0f : 430.0f);
            Box(dc, solid, Fade(0x30FFFFFF, a), PX + dx * 0.4f, PY, PW, 1.0f);
            Box(dc, solid, Fade(0xFF6BBE2E, a), PX + dx * 0.4f, PY - 6.0f, PW, 3.0f);
            // every rectangle is drawn before the first text: fills after text selection do not show
            if (count)
            {
                const FtpXfer& c = recent[0];
                Box(dc, solid, Fade(0xA0000000, a), X, BY, BW, BH);
                Box(dc, solid, Fade(0x40FFFFFF, a), X, BY - 1.0f, BW, 1.0f);
                Box(dc, solid, Fade(0x40FFFFFF, a), X, BY + BH, BW, 1.0f);
                float fx = 0.0f, fw = BW;
                if (!c.done && c.size) {
                    float f = (float)((double)c.bytes / (double)c.size);
                    fw = BW * (f > 1.0f ? 1.0f : f);
                } else if (!c.done) {
                    fw = BW * 0.25f;
                    fx = Tri(t, 1400) * (BW - fw);
                }
                if (fw < 4.0f) fw = 4.0f;
                const DWORD top = c.done ? 0xFF7FA85C : 0xFF9BE04F, bot = c.done ? 0xFF4F7A33 : 0xFF4C9A1E;
                Box(dc, solid, Fade(top, a), X + fx, BY + 2.0f, fw, 8.0f);
                Box(dc, solid, Fade(bot, a), X + fx, BY + 10.0f, fw, 8.0f);
            }
            if (!error)
            {
                Box(dc, solid, Fade(0x30FFFFFF, a), X, PY + 322.0f, BW, 1.0f);
                for (int i = 1; i < 4; i++)
                    Box(dc, solid, Fade(0x30FFFFFF, a), X + kCx[i] - 20.0f, PY + 342.0f, 1.0f, 70.0f);
            }
        }
        Place(dc, iconBrush, TX, TY - 49.0f, 221.0f, 372.0f, Fade(0xFFFFFFFF, a));
        Place(dc, bLegend, PX + 24.0f + dx * 0.4f, 596.0f, 32.0f, 32.0f, Fade(0xFFFFFFFF, a));
        if (title && body)
        {
            WCHAR wide[96];
            XuiFontSelect(dc, title);
            Shadowed(dc, TX, TY + 240.0f, L"FTP Server", Fade(0xFFFFFFFF, a), a);
            XuiFontSelect(dc, body);
            if (error)
            {
                Widen(wide, error, 96);
                Shadowed(dc, X, PY + 28.0f, wide, Fade(0xFFFFFFFF, a), a);
            }
            else
            {
                // the figure
                WCHAR fig[24];
                WCHAR* q = fig;
                IntText(q, rate / 10);
                *q++ = L'.';
                *q++ = (WCHAR)(L'0' + rate % 10);
                *q = 0;
                if (rate)
                {
                    if (bigFont) XuiFontSelect(dc, bigFont);
                    Shadowed(dc, X, PY + 18.0f, fig, Fade(0xFFFFFFFF, a), a);
                    XuiFontSelect(dc, body);
                    Shadowed(dc, X, PY + 112.0f, L"MB/s", Fade(0xFF8CD84A, a), a);
                }
                else
                    Shadowed(dc, X, count ? PY + 60.0f : PY + 120.0f, FtpClients() ? L"Connected" : L"Waiting for a client", Fade(0xFF8CD84A, a), a);
                // the current file: name and size above a bar in the tile's green
                if (count)
                {
                    const FtpXfer& c = recent[0];
                    WCHAR line[96];
                    WCHAR* p = line;
                    Cat(p, c.done ? (c.store ? L"Downloaded  " : L"Uploaded  ") : c.store ? L"Downloading  " : L"Uploading  ");
                    FileName(p, c.name);
                    WCHAR sz[32];
                    WCHAR* s2 = sz;
                    SizeText(s2, c.bytes);
                    if (c.size) { Cat(s2, L" / "); SizeText(s2, c.size); }
                    const float left = BW - (float)(s2 - sz) * 16.0f;       // room for the size, wide enough for M and B
                    Shadowed(dc, X, PY + 158.0f, line, Fade(0xFFFFFFFF, a), a, left - 16.0f);
                    Shadowed(dc, X, PY + 158.0f, sz, Fade(0xFF909090, a), a, -BW);
                }
                // the others that run at the same time, how far they are in the bar's green; then the files that are done
                for (int i = 1; i < count && i < 3; i++)
                {
                    const FtpXfer& f = recent[i];
                    const float y = BY + 36.0f + (i - 1) * 34.0f;
                    WCHAR line[96];
                    WCHAR* p = line;
                    Cat(p, f.done ? (f.store ? L"Downloaded  " : L"Uploaded  ") : f.store ? L"Downloading  " : L"Uploading  ");
                    FileName(p, f.name);
                    WCHAR sz[32];
                    WCHAR* s2 = sz;
                    SizeText(s2, f.bytes);
                    if (!f.done && f.size) { Cat(s2, L" / "); SizeText(s2, f.size); }
                    const float left = BW - (float)(s2 - sz) * 16.0f;       // room for the size, wide enough for M and B
                    Shadowed(dc, X, y, line, Fade(0xFFD8D8D8, a), a, left - 16.0f);
                    Shadowed(dc, X, y, sz, Fade(f.done ? 0xFF909090 : 0xFF8CD84A, a), a, -BW);
                }
                // the login: four small columns, a grey label over a white value
                Widen(wide, ip, 96);
                static const wchar_t* const labels[4] = { L"ADDRESS", L"PORT", L"USER", L"PASSWORD" };
                const wchar_t* const values[4] = { wide, L"21", L"xbox", L"xbox" };
                const float* cx = kCx;
                for (int i = 0; i < 4; i++)
                {
                    Shadowed(dc, X + cx[i], PY + 338.0f, labels[i], Fade(0xFF8CD84A, a * 0.8f), a);
                    Shadowed(dc, X + cx[i], PY + 376.0f, values[i], Fade(0xFFFFFFFF, a), a);
                }
            }
            Shadowed(dc, PX + 68.0f + dx * 0.4f, 594.0f, L"Back", Fade(0xFFFFFFFF, a), a);
        }
        XuiEnd(dc);
        XuiPresent(dc, 0, 0, 0);
        XuiSelect(dc, 0);
        if (solid) XuiBrushDestroy(solid);
    }
    *external = wasExternal;
}

static void Hex(WCHAR*& p, DWORD value)
{
    for (int shift = 28; shift >= 0; shift -= 4) *p++ = "0123456789ABCDEF"[(value >> shift) & 15];
}
static const WCHAR* IconUrl(WCHAR* url)     // [32]
{
    wcscpy(url, L"memory://");
    WCHAR* p = url + 9;
    Hex(p, (DWORD)kFtpIcon);
    *p++ = L',';
    Hex(p, sizeof(kFtpIcon));
    *p = 0;
    return url;
}

static bool BHeld()
{
    for (DWORD i = 0; i < 4; ++i) {
        XINPUT_STATE state;
        if (XInputGetState(i, &state) == ERROR_SUCCESS && (state.Gamepad.wButtons & XINPUT_GAMEPAD_B)) return true;
    }
    return false;
}

static void FtpScreen()
{
    char ip[16];
    const char* error = FtpStart(ip);
    g_nhid = 0;
    Hide();
    void* title = 0;
    void* body = 0;
    bigFont = 0;                    // still set: from a dash that ended with this screen open
    XuiFont(L"ConvectionUI", 30.0f, 0, 0, &title);
    XuiFont(L"ConvectionUI", 22.0f, 0, 0, &body);
    XuiFont(L"ConvectionUI", 64.0f, 0, 0, &bigFont);
    bLegend = Load(L"controlpack.xzp", L"Legend_B.png");
    WCHAR url[32];
    if (XuiTextureBrush(IconUrl(url), &iconBrush) < 0) iconBrush = 0;
    Sleep(100);     // let the dash's last frame reach the display
    const DWORD start = GetTickCount();
    DWORD prev = start, sample = start, lastBytes = FtpBytes(), rate = 0;
    bool released = false;
    for (;;) {      // the dash is blocked while this is open: transfers get the whole console
        const DWORD now = GetTickCount(), t = now - start;
        const float ms = (float)(now - prev);
        prev = now;
        if (now - sample >= 500) {
            const DWORD bytes = FtpBytes();
            rate = (DWORD)(((unsigned __int64)(bytes - lastBytes) * 10000) / ((now - sample) * 1048576ull) );
            if (bytes != lastBytes && !rate) rate = 1;
            if (rate) XamResetInactivity();     // or auto-off ends a long transfer: nobody touches a controller
            lastBytes = bytes;
            sample = now;
            Hide();
            if (FtpMoved(ip)) { FtpStop(); error = FtpStart(ip); }
        }
        float a = t >= 350 ? 1.0f : (float)t / 350.0f;
        a = 1.0f - (1.0f - a) * (1.0f - a);                 // ease out
        Frame(title, body, ip, error, a, t, rate > 999 ? 999 : rate, ms);
        bool held = BHeld();
        if (held && released) break;
        if (!held) released = true;
        if (XamIsUIActive()) released = false;      // the B that closes the Guide is not for this screen
        Sleep(1);
    }
    Unhide();
    FtpStop();
    if (bLegend) XuiBrushDestroy(bLegend);
    bLegend = 0;
    if (iconBrush) XuiBrushDestroy(iconBrush);
    iconBrush = 0;
    if (title) XuiFontRelease(title);
    if (body) XuiFontRelease(body);
    if (bigFont) XuiFontRelease(bigFont);
    bigFont = 0;
    while (BHeld()) Sleep(30);
    XINPUT_KEYSTROKE key;       // the B press must not reach the dash afterwards
    while (XInputGetKeystroke(XUSER_INDEX_ANY, XINPUT_FLAG_GAMEPAD, &key) == ERROR_SUCCESS) {}
}

// ---- hooks ----
static bool ftpTile;    // the slot scene being created is ours

// Our epix object names its own scene so it can be told apart; it is really the Settings slot.
static int ScenePathHook(const wchar_t* path, const wchar_t* fallback, WCHAR* file, int fileChars, WCHAR* package, int packageChars, int* flags)
{
    ftpTile = path && !wcscmp(path, L"FtpSettings");
    return DashScenePath(ftpTile ? L"EsSettings" : path, fallback, file, fileChars, package, packageChars, flags);
}

// Called while the Settings slot scene initialises: background at self+8, icon at self+12.
static int SlotImagesHook(BYTE* self, const wchar_t* background, const wchar_t* icon)
{
    if (!ftpTile) return DashSlotImages(self, background, icon);
    ftpTile = false;
    int result = DashSlotImages(self, background, NULL);
    WCHAR url[32];
    *(DWORD*)(self + 12) = DashTexture(IconUrl(url), 0);
    return result;
}

// A panel's EpixCmd action: {type, command name, ...}.
static int CommandHook(int scene, int context, const wchar_t** action, int panel)
{
    if (!action || !action[1] || wcscmp(action[1], L"EcPrismFtp")) return DashCommand(scene, context, action, panel);
    FtpScreen();
    return 0;
}

// ---- the tile ----
static void Insert(char* at, char*& end, const char* text, DWORD length)
{
    memmove(at + length, at, end - at);
    memcpy(at, text, length);
    end += length;
}

// Drops the channel's comments and indentation to make room, then adds a slot after Settings (the last one).
static void AddTile()
{
    static const char kSlot[] = "<slot><name>FTP</name><description>FTP Server</description><epixid>FTP</epixid>"
        "<onclick><button>A</button><helptext>%EvResStr(IDS_SELECTSLOT)%</helptext><action>EpixCmd</action>"
        "<cmd>EcPrismFtp</cmd></onclick><tracking>none</tracking></slot>";
    static const char kEpix[] = "<epix><id>FTP</id><format>EpixScene</format><path>FtpSettings</path></epix>";

    char* xml = CHANNEL;
    DWORD protect = MmQueryAddressProtect(xml);
    MmSetAddressProtect(xml, CHANNEL_SIZE, PAGE_READWRITE);
    char* out = xml;
    const char* limit = xml + CHANNEL_SIZE;
    for (const char* in = xml; in < limit; ) {
        if (limit - in >= 4 && !memcmp(in, "<!--", 4)) {
            while (limit - in > 3 && memcmp(in, "-->", 3)) ++in;
            in += 3;
        } else if (out > xml && out[-1] == '>' && (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n')) {
            ++in;
        } else {
            *out++ = *in++;
        }
    }
    char* epix = xml;
    while (epix < out - 6 && memcmp(epix, "<epix>", 6)) ++epix;
    if (epix < out - 6 && (DWORD)(out - xml) + sizeof(kSlot) + sizeof(kEpix) - 2 <= CHANNEL_SIZE) {
        Insert(out - 13, out, kEpix, sizeof(kEpix) - 1);      // before </channeldef>
        Insert(epix, out, kSlot, sizeof(kSlot) - 1);
    }
    memset(out, '\n', limit - out);
    if (protect) MmSetAddressProtect(xml, CHANNEL_SIZE, protect);
}

// ---- patching ----
__declspec(naked) static void InvalidateLine(void*)
{
    __asm {
        icbi r0, r3
        blr
    }
}

// dash_29ad, the launch of an installed item's default.xex: our packages start their game folder instead
static int LaunchHook(BYTE* item, const char* file)
{
    if (MmIsAddressValid(item + 264) && !memcmp(item + 264, "PRISM", 5) && PackageLaunch((const char*)item + 264)) return 0;
    return ((int (*)(BYTE*, const char*, int, int))0x921F6808)(item, file, 0, 0);
}
// The dash builds its Games list through the content enumerators: the index of our games is read before any of them starts,
// without one they come once the folders have been read.
typedef int (*Enum8)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD);
#define ENUM_HOOK(name, target) \
    static int name(DWORD a, DWORD b, DWORD c, DWORD d, DWORD e, DWORD f, DWORD g, DWORD h) \
    { PackagesStart(); return ((Enum8)(target))(a, b, c, d, e, f, g, h); }
ENUM_HOOK(EnumAggHook, 0x92741204)      // XamContentAggregateCreateEnumerator
ENUM_HOOK(EnumCreateHook, 0x92741b54)   // XamContentCreateEnumerator
ENUM_HOOK(EnumIntHook, 0x92741904)      // XamContentCreateEnumeratorInternal
// ---- no wait for Xbox Live at boot ----
// The dash holds its loading screen until xam's logon queue is empty, which on 17559 takes two full Live logons (27 s
// measured). It now comes up on its embedded home page as if offline, and gets the sign-in event once the first
// channel page runs; from there the stock code switches to the Live home page.
static volatile bool g_liveSync;
#define ChannelEvent ((int (*)(int, void*, int))0x922C9AA8)
#define ChannelState (*(volatile int*)0x92828BF4)
#define ChannelReady (ChannelState >= 2 && *(void* volatile*)0x92828CE8)    // up, with a current page

// A failed homepage.xml download (1; 2 is off by configuration) blocks another try for 15 minutes, even after Live
// went down and came back. Forget it while offline.
static void ForgetHomeFailure()
{
    if (!*(volatile int*)0x92828CEC && *(volatile int*)0x92828CF0 == 1) *(volatile int*)0x92828CF0 = 0;
}
// ---- Live sign-in retry ----
// xam signs in to Live once, as the dash starts. When the network isn't up yet that fails on the DNS lookup, and
// nothing tries again. While home is on screen, ask for the same logon again, a few times and further and further apart.
static volatile bool g_dnsFail, g_logon;    // the last logon failed on DNS; Watch is to start a logon
static volatile DWORD g_failTick;
static volatile int g_tries;
void LiveStatus(DWORD status)               // every connection status xam broadcasts
{
    if (status == 0x80151903) { g_failTick = GetTickCount(); g_dnsFail = true; }
    else if (status == 0x001510F0) { g_dnsFail = false; g_tries = 0; }      // connected
}
static void RetryTick()                     // home page timer, dash thread
{
    static const BYTE kDelay[] = { 3, 5, 10, 15, 30, 60, 60, 60 };      // seconds
    if (!g_dnsFail || g_tries >= sizeof(kDelay) || GetTickCount() - g_failTick < kDelay[g_tries] * 1000u) return;
    bool local = false;
    for (int i = 0; i < 4; ++i) {
        int state = XUserGetSigninState(i);
        if (state == eXUserSigninState_SignedInToLive) { g_dnsFail = false; return; }
        if (state == eXUserSigninState_SignedInLocally) local = true;
    }
    if (!local) return;
    g_dnsFail = false;                      // set again if this one fails too
    LogNotify(0xE5000000, ++g_tries, 0);
    g_logon = true;
}
static void StartLogon()                    // Watch thread: from a system thread xam runs it as a task of its own
{
    // the logon xam does at the dash's start (0x8169F458): (no auto sign-in, don't wait, for the dash). It keeps
    // the signed-in profiles.
    const DWORD* f = (const DWORD*)0x816DD308;
    if (f[0] == 0x7D8802A6 && f[1] == 0x480500BD) ((void (*)(int, int, int))f)(0, 0, 1);
}

static void TellChanged();                      // gamelib.inl
static void ChannelTickHook(void* manager)      // the channel page's 20 ms timer
{
    ((void (*)(void*))0x922CE690)(manager);
    RetryTick();
    TellChanged();
    if (g_liveSync && ChannelReady) {
        g_liveSync = false;
        LibraryScan();
        GamesHome();
        GuideDashPath();
        LogNotify(0xE4000000, *(volatile DWORD*)0x92828CEC, *(volatile DWORD*)0x92800F84);     // caller: launch data type
        // as sub_92141DA0 sends it: the handler reads the XUID through the pointer
        DWORD user = *(volatile DWORD*)(0x92800DF8 + 300);
        ULONGLONG xuid = 0;
        ((int (*)(DWORD, DWORD, ULONGLONG*))0x92740784)(user, 1, &xuid);    // XamUserGetXUID
        ForgetHomeFailure();
        ChannelEvent(2, &xuid, XUserGetSigninState(user));      // sign-in changed; does nothing if Live is still down
    }
}
// The sign-in handler's event to the channel manager. While the manager starts it would set the Live flag
// without queuing the Live page, and the dash would wait for that page forever; ChannelTickHook sends it later.
static int SignInEventHook(int event, void* xuid, int state)
{
    if (ChannelState > 0 && !ChannelReady) {
        g_liveSync = true;
        LogNotify(0xE4000001, state, 0);
        return 0;
    }
    ForgetHomeFailure();
    return ChannelEvent(event, xuid, state);
}
struct Word { DWORD at, original, value; };
static const Word kWords[] = {
    { 0x9214287C, 0x396B0003, 0x39600003 },     // always wait for the embedded page, never for homepage.xml
    { 0x922CE63C, 0x4BE70C3D, 0x38600000 },     // the channel manager starts offline
    { 0x92020FE0, 0xB4F0000C, 0xB4F000F0 },     // the collections arcade, games and demos are asked at InCollectionHook, too
    { 0x92020FE4, 0x30246088, 0xF024F088 },
    { 0x92270374, 0x419A00C0, 0x419A00BC },     // the collection "homebrew" is laid out as the others: r10 = 0 before it is stored
    { 0x92270380, 0x480000B4, 0x480000B0 },
    { 0x92141F40, 0x485FE8A5, 0x60000000 },     // no XamUserFlushLogonQueue; its status stays 0, done. Last on purpose
};
#define WORDS (sizeof(kWords) / sizeof(kWords[0]))

static void Poke(DWORD at, DWORD value);
#include "pages/dashcalls.inl"
#include "gamelib.inl"
struct Patch { DWORD at, original; void* hook; };

static const Patch kPatches[] = {        // all or none, with kWords
    { 0x922D2F08, 0x4BFFFAE9, (void*)ScenePathHook },
    { 0x922E1310, 0x48001159, (void*)SlotImagesHook },
    { 0x922D4A54, 0x4BFFECE5, (void*)CommandHook },
    { 0x921F7358, 0x4BFFF4B0, (void*)LaunchHook },
    { 0x921F31A4, 0x4854E061, (void*)EnumAggHook },
    { 0x92201DC8, 0x4853F43D, (void*)EnumAggHook },
    { 0x92527ADC, 0x48219729, (void*)EnumAggHook },
    { 0x92527C7C, 0x48219589, (void*)EnumAggHook },
    { 0x9249BF60, 0x482A5BF4, (void*)EnumCreateHook },
    { 0x922C04A4, 0x48481461, (void*)EnumIntHook },
    { 0x922D81D0, 0x4BFF64C1, (void*)ChannelTickHook },
    { 0x92141E2C, 0x48187C7D, (void*)SignInEventHook },
    GAME_CALLS
};
#define PATCHES (sizeof(kPatches) / sizeof(kPatches[0]))
static const Patch kCalls[] = { DASH_CALLS };       // each on its own: one that isn't as expected is left as it is
#define CALLS (sizeof(kCalls) / sizeof(kCalls[0]))

static void Poke(DWORD at, DWORD value)
{
    void* p = (void*)at;
    DWORD protect = MmQueryAddressProtect(p);
    MmSetAddressProtect(p, 4, PAGE_READWRITE);
    *(volatile DWORD*)p = value;
    __dcbst(0, p);
    __sync();
    InvalidateLine(p);
    __sync();
    __emit(0x4C00012C);     // isync
    if (protect) MmSetAddressProtect(p, 4, protect);
}

static bool DashIsStock()
{
    // the channel is the image's last part and AddTile changes it: with it as it was this is a 9199 dash, whole and not ours yet
    if (!MmIsAddressValid(CHANNEL) || !MmIsAddressValid(CHANNEL + CHANNEL_SIZE - 1) || memcmp(CHANNEL, "<?xml", 5) ||
        memcmp(CHANNEL + CHANNEL_SIZE - 15, "</channeldef>\r\n", 15)) return false;
    static DWORD told;
    DWORD at = 0;
    for (int i = 0; i < PATCHES + WORDS && !at; ++i) {
        const DWORD* p = i < PATCHES ? &kPatches[i].at : &kWords[i - PATCHES].at;       // at, original
        if (!MmIsAddressValid((void*)p[0]) || *(DWORD*)p[0] != p[1]) at = p[0];
    }
    // patched by something else: nothing of ours goes in, and the log says why
    if (at && at != told) LogNotify(0xE6000007, at, MmIsAddressValid((void*)at) ? *(DWORD*)at : 0);
    told = at;
    return !at;
}

static int UnknownCalls()                   // the image is complete here: DashIsStock looked at its last part, the channel
{
    int n = 0;
    for (int i = 0; i < CALLS; ++i) n += *(DWORD*)kCalls[i].at != kCalls[i].original;
    return n;
}
static void Put(const Patch& patch)         // b / bl to the hook, keeping the link bit
{
    Poke(patch.at, 0x48000000 | (((DWORD)patch.hook - patch.at) & 0x03FFFFFC) | (patch.original & 1));
}

// The plugin outlives titles, so watch for 9199's dash being launched (again).
static DWORD WINAPI Watch(LPVOID)
{
    LARGE_INTEGER delay;
    delay.QuadPart = -100000;       // 10 ms: the tile must be in place before the dash reads its channel
    bool again = false;             // unknown calls get one more look before they are left out
    for (;;) {
        if (DashIsStock() && (again || !(again = UnknownCalls() != 0))) {
            again = false;
            PackagesReset();
            GamesReset();
            GameLibReset();
            LibraryReset();
            LogNotify(0xE2000000, 0, 0);
            g_dashStarts++;
            AddTile();
            g_liveSync = true;
            g_tries = 0;
            g_logon = false;
            for (int i = 0; i < CALLS; ++i) {
                DWORD is = *(DWORD*)kCalls[i].at;
                if (is == kCalls[i].original) Put(kCalls[i]);
                else LogNotify(0xE6000003, kCalls[i].at, is);
            }
            CdRipDash();
            for (int i = 0; i < PATCHES; ++i) Put(kPatches[i]);
            for (int i = 0; i < WORDS; ++i) Poke(kWords[i].at, kWords[i].value);
        }
        if (g_logon) { g_logon = false; StartLogon(); }
        MusicPace();
        GuideTick();
        KeDelayExecutionThread(0, FALSE, &delay);
    }
}

void DashStartPatcher()
{
    HANDLE thread;
    DWORD id;
    // On its own core and above the dash: sharing the boot core at normal priority it got no time while the dash
    // loaded, and the tile came after the channel had been read.
    if ((LONG)ExCreateThread(&thread, 0x4000, &id, NULL, Watch, NULL, 2 | CREATE_SUSPENDED) < 0) return;     // 2: system thread
    XSetThreadProcessor(thread, 4);
    SetThreadPriority(thread, THREAD_PRIORITY_TIME_CRITICAL);     // a few instructions every 10 ms, also under a busy game
    ResumeThread(thread);
}
