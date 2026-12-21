// Adds an "FTP Server" tile after Settings on the 9199 dash's My Xbox channel and draws its still screen.
#include "plugin.h"
#include <ppcintrinsics.h>
#include "ftpicon.h"
// Satisfies the float reference ourselves: libcmt's would drag its float formatting and heap into the plugin.
extern "C" int _fltused = 0x9875;

extern "C" {
    BOOL MmIsAddressValid(void*);
    DWORD MmQueryAddressProtect(void*);
    void MmSetAddressProtect(void*, DWORD, DWORD);
    LONG KeDelayExecutionThread(int, int, LARGE_INTEGER*);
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
static void Line(void* dc, float x, float y, const wchar_t* text)
{
    float rect[4] = { 0.0f, 0.0f, 1280.0f - x, 60.0f };
    MoveTo(dc, x, y);
    XuiText(dc, text, -1, 0, 0, rect, 0.0f);
}

static DWORD Fade(DWORD argb, float a) { return ((DWORD)((argb >> 24) * a) << 24) | (argb & 0xFFFFFF); }

// Text with the dash's soft drop shadow: a dark copy one pixel and a half down and right, then the real thing.
static void Shadowed(void* dc, float x, float y, const wchar_t* text, DWORD argb, float a)
{
    XuiColor(dc, Fade(0xA0000000, a));
    Line(dc, x + 1.5f, y + 1.5f, text);
    XuiColor(dc, argb);
    Line(dc, x, y, text);
}

// A picture from one of the dash's archives. The brush matrix at +0x18 maps screen positions to UVs.
// The DC keeps a bare pointer to the selected brush: the caller destroys it after the frame.
static BYTE* Load(const wchar_t* archive, const wchar_t* name)     // a texture brush, made once and kept
{
    WCHAR locator[64];
    BYTE* brush = 0;
    if (!DashLocator(0, archive, name, locator, 64) || XuiTextureBrush(locator, &brush) < 0)
        return 0;
    return brush;
}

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

static float Root(float v)
{
    if (v <= 0.0f) return 0.0f;
    float g = v > 1.0f ? v * 0.5f : 1.0f;
    for (int i = 0; i < 6; i++) g = 0.5f * (g + v / g);
    return g;
}

// A circle outline built from one-pixel rows.
static void Ring(void* dc, BYTE* brush, float cx, float cy, float r, float thick, DWORD argb)
{
    const float ri = r > thick ? r - thick : 0.0f;
    for (int i = -(int)r; i < (int)r; i += 2)
    {
        const float yy = i + 1.0f;
        const float wo = Root(r * r - yy * yy);
        const float wi = yy * yy < ri * ri ? Root(ri * ri - yy * yy) : 0.0f;
        if (wi > 0.0f)
        {
            Box(dc, brush, argb, cx - wo, cy + i, wo - wi, 2.0f);
            Box(dc, brush, argb, cx + wi, cy + i, wo - wi, 2.0f);
        }
        else
            Box(dc, brush, argb, cx - wo, cy + i, wo * 2.0f, 2.0f);
    }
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

typedef BYTE* (*ObjFn)(void*, void*);
static bool NameIs(const WCHAR* w, const char* n) { if (!w) return false; while (*n) if (*w++ != (WCHAR)*n++) return false; return !*w; }
static void* FindByName(void* h, const char* name, int depth)
{
    if (!h || depth > 6) return 0;
    BYTE* o = ((ObjFn)0x921D9F40)(h, *(void**)0x92807010);
    if (!o) return 0;
    if (NameIs(*(const WCHAR**)(o + 4), name)) return h;
    for (DWORD* n = *(DWORD**)(o + 28); n; n = (DWORD*)n[9])
        if (void* r = FindByName((void*)*n, name, depth + 1)) return r;
    return 0;
}


typedef int (*SetPosFn)(void*, float*);
static void* g_hid[64]; static float g_pos[64][3]; static int g_nhid;
static void* SceneRoot() { BYTE* m = (BYTE*)DashModule; void* r = *(void**)(m + 76); return r ? r : *(void**)(m + 8); }
// Park the dash's foreground layers off screen so only the backdrop shows; Unhide puts them back.
static void Park(void* h)
{
    BYTE* o = ((ObjFn)0x921D9F40)(h, *(void**)0x92807010);
    if (!o || g_nhid >= 64) return;
    g_hid[g_nhid] = h; for (int k = 0; k < 3; k++) g_pos[g_nhid][k] = *(float*)(o + 44 + 4 * k);
    float p[3] = { 5000.0f, g_pos[g_nhid][1], g_pos[g_nhid][2] };
    ((SetPosFn)0x92189cb8)(h, p);
    g_nhid++;
}
static void Hide()
{
    static const char* const names[] = { "ChannelLayer", "AnchorLayer", "XuiScene1", "Legend" };
    g_nhid = 0;
    for (int i = 0; i < 4; i++) if (void* h = FindByName(SceneRoot(), names[i], 0)) Park(h);
    if (void* hp = FindByName(SceneRoot(), "HomePageScene1", 0))
    {
        BYTE* o = ((ObjFn)0x921D9F40)(hp, *(void**)0x92807010);
        if (o) for (DWORD* n = *(DWORD**)(o + 28); n; n = (DWORD*)n[9])
        {
            BYTE* c = ((ObjFn)0x921D9F40)((void*)*n, *(void**)0x92807010);
            if (c && NameIs(*(const WCHAR**)(c + 4), "__PanelScene__")) Park((void*)*n);
        }
    }
}

static char g_tree[30000]; static int g_treeLen;
static void Hex(DWORD v) { for (int i = 28; i >= 0; i -= 4) g_tree[g_treeLen++] = "0123456789ABCDEF"[(v >> i) & 15]; g_tree[g_treeLen++] = ' '; }
static void Walk(void* h, int depth)
{
    if (!h || depth > 5 || g_treeLen > 29000) return;
    BYTE* o = ((ObjFn)0x921D9F40)(h, *(void**)0x92807010);
    if (!o) return;
    for (int i = 0; i < depth; i++) g_tree[g_treeLen++] = ' ';
    Hex((DWORD)h); Hex(*(DWORD*)(o + 44)); Hex(*(DWORD*)(o + 84)); Hex(*(DWORD*)(o + 228));
    const WCHAR* w = *(const WCHAR**)(o + 4);
    for (int i = 0; w && i < 40 && w[i] >= 0x20 && w[i] < 0x7F; i++) g_tree[g_treeLen++] = (char)w[i];
    g_tree[g_treeLen++] = '\n';
    for (DWORD* n = *(DWORD**)(o + 28); n; n = (DWORD*)n[9]) Walk((void*)*n, depth + 1);
}
static void DumpTree()
{
    Walk(SceneRoot(), 0);
    HANDLE f = CreateFileA("Hdd1:\\tree2.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) { DWORD d; WriteFile(f, g_tree, g_treeLen, &d, NULL); CloseHandle(f); }
}
static void Unhide() { for (int i = 0; i < g_nhid; i++) ((SetPosFn)0x92189cb8)(g_hid[i], g_pos[i]); g_nhid = 0; }



static BYTE* bLegend;

// rate is in tenths of a megabyte per second, or 0 when idle. The dash's own scene is the backdrop.
static void Frame(void* title, void* body, const char* ip, const char* error, float a, DWORD t, DWORD rate, DWORD fps, float ms)
{
    void* dc = DashDC;
    BYTE* module = (BYTE*)DashModule;
    if (!dc || !module)
        return;
    DashRunFrame(module, (double)ms);
    int* external = (int*)((BYTE*)dc + 240);
    const int wasExternal = *external;
    *external = 0;
    if (XuiBegin(dc, 0xFF000000) >= 0)
    {
        BYTE ctx[32], ctx2[32];
        DashRenderSetup(ctx, ctx2, dc, -1, 1);
        void* root = *(void**)(module + 76);
        if (!root) root = *(void**)(module + 8);
        DashRenderScene(root, ctx);
        const float L = 428.0f, V = 628.0f, dy = (1.0f - a) * 24.0f;     // the panel slides up as it fades in
        BYTE* solid = 0;
        XuiSolidBrush(0xFF000000, &solid);
        MoveTo(dc, 0.0f, 0.0f);
        if (solid)
        {
            const float ph = (float)(t % (rate ? 1200 : 2400)) / (rate ? 1200.0f : 2400.0f);
            if (!error)
                Ring(dc, solid, L + 6.0f, 471.0f + dy, 6.0f + ph * 26.0f, 2.0f, Fade(0x908CD84A, a * (1.0f - ph) * 0.8f));
            Box(dc, solid, Fade(0xC0000000, a), 388.0f, 270.0f + dy, 504.0f, error ? 90.0f : 232.0f);   // panel
            Box(dc, solid, Fade(0x30FFFFFF, a), 388.0f, 270.0f + dy, 504.0f, 1.0f);                     // panel top edge
            Box(dc, solid, Fade(0xFF6BBE2E, a), 388.0f, 262.0f + dy, 504.0f, 3.0f);                     // green rule
            if (!error)
            {
                static const BYTE half[12] = { 3, 4, 5, 5, 6, 6, 6, 6, 5, 5, 4, 3 };       // a round dot
                const float glowing = rate ? 1.0f : 0.6f + 0.4f * Tri(t, 1600);
                for (int i = 0; i < 12; i++)
                    Box(dc, solid, Fade(0xFF8CD84A, a * glowing), L + 6.0f - half[i], 465.0f + dy + i, half[i] * 2.0f, 1.0f);
            }
        }
        Place(dc, bLegend, L, 524.0f + dy, 32.0f, 32.0f, Fade(0xFFFFFFFF, a));
        if (title && body)
        {
            WCHAR wide[96];
            XuiFontSelect(dc, title);
            Shadowed(dc, L, 205.0f + dy, L"FTP Server", Fade(0xFFFFFFFF, a), a);
            XuiFontSelect(dc, body);
            if (error)
            {
                Widen(wide, error, 96);
                Shadowed(dc, L, 285.0f + dy, wide, Fade(0xFFFFFFFF, a), a);
            }
            else
            {
                Widen(wide, ip, 96);
                static const wchar_t* const labels[4] = { L"IP address", L"Port", L"User name", L"Password" };
                const wchar_t* const values[4] = { wide, L"21", L"xbox", L"xbox" };
                for (int i = 0; i < 4; i++)
                {
                    Shadowed(dc, L, 282.0f + dy + i * 38.0f, labels[i], Fade(0xFFD8D8D8, a), a);
                    Shadowed(dc, V, 282.0f + dy + i * 38.0f, values[i], Fade(0xFFFFFFFF, a), a);
                }
                WCHAR status[40];
                if (rate)
                {
                    static const wchar_t head[] = L"Transferring  ";
                    WCHAR* p = status;
                    for (const wchar_t* h = head; *h;) *p++ = *h++;
                    IntText(p, rate / 10);
                    *p++ = L'.';
                    *p++ = (WCHAR)(L'0' + rate % 10);
                    for (const wchar_t* u = L" MB/s"; *u;) *p++ = *u++;
                    *p = 0;
                }
                else
                    wcscpy(status, L"Server running");
                Shadowed(dc, L + 24.0f, 450.0f + dy, status, Fade(0xFF8CD84A, a), a);
            }
            { WCHAR f[12], *q = f; IntText(q, fps); *q++ = L' '; *q++ = L'f'; *q++ = L'p'; *q++ = L's'; *q = 0;
              Shadowed(dc, 1160.0f, 20.0f, f, 0x90FFFFFF, 1.0f); }
            Shadowed(dc, L + 44.0f, 522.0f + dy, L"Back", Fade(0xFFFFFFFF, a), a);
        }
        XuiEnd(dc);
        XuiPresent(dc, 0, 0, 0);
        XuiSelect(dc, 0);
        if (solid) XuiBrushDestroy(solid);
    }
    *external = wasExternal;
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
    Hide();
    void* title = 0;
    void* body = 0;
    XuiFont(L"ConvectionUI", 30.0f, 0, 0, &title);
    XuiFont(L"ConvectionUI", 22.0f, 0, 0, &body);
    bLegend = Load(L"controlpack.xzp", L"Legend_B.png");
    Sleep(100);     // let the dash's last frame reach the display
    const DWORD start = GetTickCount();
    DWORD prev = start, sample = start, lastBytes = FtpBytes(), rate = 0, frames = 0, fps = 0, fpsT = start;
    bool released = false;
    for (;;) {      // the dash is blocked while this is open: transfers get the whole console
        const DWORD now = GetTickCount(), t = now - start;
        const float ms = (float)(now - prev);
        prev = now;
        if (now - sample >= 500) {
            const DWORD bytes = FtpBytes();
            rate = (DWORD)(((unsigned __int64)(bytes - lastBytes) * 20000) / ((now - sample) * 1048576ull) );
            if (bytes != lastBytes && !rate) rate = 1;
            lastBytes = bytes;
            sample = now;
        }
        float a = t >= 350 ? 1.0f : (float)t / 350.0f;
        a = 1.0f - (1.0f - a) * (1.0f - a);                 // ease out
        Frame(title, body, ip, error, a, t, rate > 999 ? 999 : rate, fps, ms);
        frames++;
        if (now - fpsT >= 1000) { fps = frames * 1000 / (now - fpsT); frames = 0; fpsT = now; }
        bool held = BHeld();
        if (held && released) break;
        if (!held) released = true;
        Sleep(1);
    }
    Unhide();
    FtpStop();
    if (bLegend) XuiBrushDestroy(bLegend);
    bLegend = 0;
    if (title) XuiFontRelease(title);
    if (body) XuiFontRelease(body);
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

static void Hex(WCHAR*& p, DWORD value)
{
    for (int shift = 28; shift >= 0; shift -= 4) *p++ = "0123456789ABCDEF"[(value >> shift) & 15];
}

// Called while the Settings slot scene initialises: background at self+8, icon at self+12.
static int SlotImagesHook(BYTE* self, const wchar_t* background, const wchar_t* icon)
{
    if (!ftpTile) return DashSlotImages(self, background, icon);
    ftpTile = false;
    int result = DashSlotImages(self, background, NULL);
    WCHAR url[32] = L"memory://";
    WCHAR* p = url + 9;
    Hex(p, (DWORD)kFtpIcon);
    *p++ = L',';
    Hex(p, sizeof(kFtpIcon));
    *p = 0;
    *(DWORD*)(self + 12) = DashTexture(url, 0);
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

static int XmlParseHook(void* ctx, char* buf, int size);
struct Patch { DWORD at, original; void* hook; };

static const Patch kPatches[] = {
    { 0x922DACF8, 0x4824CA09, (void*)XmlParseHook },
    { 0x922DAE44, 0x4824C8BD, (void*)XmlParseHook },
    { 0x922DC5F0, 0x4824B111, (void*)XmlParseHook },
    { 0x922D2F08, 0x4BFFFAE9, (void*)ScenePathHook },
    { 0x922E1310, 0x48001159, (void*)SlotImagesHook },
    { 0x922D4A54, 0x4BFFECE5, (void*)CommandHook },
    // Game Library: metadata of a content record (XamContentGetMetaDataInternal), its launch, and the content worker.
    { 0x9227A6D0, 0x484C70C5, (void*)GamesMetaDataHook },
    { 0x9227AEA0, 0x484C68F5, (void*)GamesMetaDataHook },
    { 0x9227B080, 0x484C6715, (void*)GamesMetaDataHook },
    { 0x9227B290, 0x484C6505, (void*)GamesMetaDataHook },
    { 0x9227B438, 0x484C635D, (void*)GamesMetaDataHook },
    { 0x922A35CC, 0x4849E1C9, (void*)GamesMetaDataHook },
    { 0x922C0600, 0x48481195, (void*)GamesMetaDataHook },
    { 0x922C89A0, 0x48478DF5, (void*)GamesMetaDataHook },
    { 0x92525C2C, 0x4821BB69, (void*)GamesMetaDataHook },
    { 0x9227A7B4, 0x484C6FB1, (void*)GamesAttributesHook },
    { 0x921F6874, 0x4854AA01, (void*)GamesLaunchHook },
    { 0x92202550, 0x4BFFFE01, (void*)GamesRefreshHook },
    { 0x9220258C, 0x4853E4A9, (void*)GamesLockHook },
};
#define PATCHES (sizeof(kPatches) / sizeof(kPatches[0]))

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
    for (int i = 0; i < PATCHES; ++i)
        if (!MmIsAddressValid((void*)kPatches[i].at) || *(DWORD*)kPatches[i].at != kPatches[i].original) return false;
    return MmIsAddressValid(CHANNEL) && MmIsAddressValid(CHANNEL + CHANNEL_SIZE - 1) && !memcmp(CHANNEL, "<?xml", 5) &&
        !memcmp(CHANNEL + CHANNEL_SIZE - 15, "</channeldef>\r\n", 15);
}

// The plugin outlives titles, so watch for 9199's dash being launched (again).
// The dash hands its channel to the generic XML parser; the tile goes in right before that call (the poll is a fallback).
static volatile bool g_tileDone;
static void AddTileOnce()
{
    if (g_tileDone) return;
    g_tileDone = true;
    AddTile();
}
static int XmlParseHook(void* ctx, char* buf, int size)
{
    if (buf == CHANNEL) AddTileOnce();
    return ((int (*)(void*, char*, int))0x92527700)(ctx, buf, size);
}

static DWORD WINAPI Watch(LPVOID)
{
    LARGE_INTEGER delay;
    delay.QuadPart = -100000;       // 10 ms: the tile must be in place before the dash reads its channel
    for (;;) {
        if (DashIsStock()) {
            g_tileDone = false;
            AddTileOnce();
            GamesReset();
            for (int i = 0; i < PATCHES; ++i) {
                const Patch& patch = kPatches[i];
                // b / bl to the hook, keeping the link bit
                Poke(patch.at, 0x48000000 | (((DWORD)patch.hook - patch.at) & 0x03FFFFFC) | (patch.original & 1));
            }
        }
        KeDelayExecutionThread(0, FALSE, &delay);
    }
}

void DashStartPatcher()
{
    HANDLE thread;
    DWORD id;
    ExCreateThread(&thread, 0x4000, &id, NULL, Watch, NULL, 2);     // 2: system thread
}
