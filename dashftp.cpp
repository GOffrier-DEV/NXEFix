// Adds an "FTP Server" row to the 9199 dash's Console Settings list and draws its still screen.
#include "plugin.h"
#include <ppcintrinsics.h>

extern "C" {
    BOOL MmIsAddressValid(void*);
    DWORD MmQueryAddressProtect(void*);
    void MmSetAddressProtect(void*, DWORD, DWORD);
    LONG KeDelayExecutionThread(int, int, LARGE_INTEGER*);
    DWORD ExCreateThread(HANDLE*, DWORD, DWORD*, void*, LPTHREAD_START_ROUTINE, void*, DWORD);
}

// ---- dash.xex 9199 functions ----
typedef int (*SelectedFn)(DWORD list, DWORD* index);
typedef int (*DescriptionFn)(DWORD scene, const wchar_t* text);
typedef int (*SceneReadyFn)(DWORD scene);
typedef int (*TextFn)(void* self, DWORD* item, DWORD* handled);
typedef int (*SceneFn)(BYTE* self);
typedef int (*PressFn)(BYTE* self, DWORD element, DWORD* handled);

#define Selected    ((SelectedFn)0x9222E9B8)
#define Description ((DescriptionFn)0x921F89D8)
#define SceneReady  ((SceneReadyFn)0x921F8C80)
#define DashText    ((TextFn)0x9220CE60)
#define DashSelect  ((SceneFn)0x9220D450)
#define DashPress   ((PressFn)0x9220E820)

#define FTP_ROW 8
#define SCENE(self) (*(DWORD*)((self) + 4))
#define LIST(self)  (*(DWORD*)((self) + 20))

// ---- still screen: drawn straight into the displayed surface while the dash's UI thread waits here ----
static const char kChars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZbox.:";
static const BYTE kFont[][5] = {
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},
    {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
    {0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x38},{0x44,0x28,0x10,0x28,0x44},
    {0x00,0x60,0x60,0x00,0x00},{0x00,0x36,0x36,0x00,0x00},
};

struct Screen { DWORD* pixels; DWORD width, height, pitch, physical; };

// Display controller registers: surface address at 0x6110, size at 0x6134/0x6138.
static bool GetScreen(Screen& s)
{
    volatile DWORD* regs = (volatile DWORD*)0x7FC86100;
    s.physical = regs[0x10 / 4] & 0x1FFFFFFF;
    s.width = regs[0x34 / 4];
    s.height = regs[0x38 / 4];
    if (!s.physical || s.width < 320 || s.width > 2048 || s.height < 240 || s.height > 1200) return false;
    s.pitch = (s.width + 31) & ~31;
    DWORD views[3] = { 0xA0000000 + s.physical, 0xC0000000 + s.physical, 0xE0000000 + s.physical - 0x1000 };
    for (int i = 0; i < 3; ++i) {
        s.pixels = (DWORD*)views[i];
        if (MmIsAddressValid(s.pixels)) return true;
    }
    return false;
}

static void Pixel(const Screen& s, DWORD x, DWORD y, DWORD color)
{
    if (x >= s.width || y >= s.height) return;
    s.pixels[(y & ~31) * s.pitch + (x & ~31) * 32 +
        (((x & 3) + ((y & 1) << 2) + ((x & 28) << 1) + ((y & 30) << 5)) ^ ((y & 8) << 2))] = color;
}

static void Text(const Screen& s, DWORD x, DWORD y, DWORD scale, const char* text)
{
    for (; *text; ++text, x += 6 * scale) {
        const char* c = strchr(kChars, *text);
        if (!c) continue;
        const BYTE* glyph = kFont[c - kChars];
        for (DWORD dx = 0; dx < 5 * scale; ++dx)
            for (DWORD dy = 0; dy < 7 * scale; ++dy)
                if (glyph[dx / scale] & (1 << (dy / scale))) Pixel(s, x + dx, y + dy, 0xFFFFFFFF);
    }
}

static void Draw(const Screen& s, const char* ip, const char* error)
{
    for (DWORD y = 0; y < s.height; ++y)
        for (DWORD x = 0; x < s.width; ++x) Pixel(s, x, y, 0);
    DWORD k = s.height >= 700 ? 4 : 2;
    DWORD x = s.width / 2 - 66 * k, y = s.height / 2 - 40 * k, step = 11 * k;
    char line[32] = "IP   ";
    strcat(line, ip);
    Text(s, x, y, k, error ? error : "FTP SERVER");
    Text(s, x, y + 2 * step, k, line);
    Text(s, x, y + 3 * step, k, "PORT 21");
    Text(s, x, y + 4 * step, k, "USER xbox");
    Text(s, x, y + 5 * step, k, "PASS xbox");
    Text(s, x, y + 7 * step, k, "B BACK");
    DWORD bytes = s.pitch * ((s.height + 31) & ~31) * 4;
    for (DWORD i = 0; i < bytes; i += 128) __dcbst(i, s.pixels);
    __sync();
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
    Sleep(100);     // let the dash's last frame reach the display
    DWORD drawn = 0;
    bool released = false;
    for (;;) {
        Screen s;
        if (GetScreen(s) && s.physical != drawn) {
            Draw(s, ip, error);
            drawn = s.physical;
        }
        bool held = BHeld();
        if (held && released) break;
        if (!held) released = true;
        Sleep(30);
    }
    FtpStop();
    while (BHeld()) Sleep(30);
    XINPUT_KEYSTROKE key;       // the B press must not reach the dash afterwards
    while (XInputGetKeystroke(XUSER_INDEX_ANY, XINPUT_FLAG_GAMEPAD, &key) == ERROR_SUCCESS) {}
}

// ---- hooks ----
static int TextHook(void* self, DWORD* item, DWORD* handled)
{
    if (item[0] != FTP_ROW) return DashText(self, item, handled);
    item[3] = (DWORD)L"FTP Server";
    *handled = 1;
    return 0;
}

static int SelectHook(BYTE* self)
{
    if (Selected(LIST(self), NULL) != FTP_ROW) return DashSelect(self);
    if (SceneReady(SCENE(self))) {
        *(WCHAR*)(self + 24) = 0;       // value text
        *(DWORD*)(self + 552) = 0;      // value count
        *(DWORD*)(self + 556) = 0;
        Description(SCENE(self), L"Share this console's drives over the network with an FTP client.");
    }
    return 0;
}

static int PressHook(BYTE* self, DWORD element, DWORD* handled)
{
    if (element != LIST(self) || Selected(element, NULL) != FTP_ROW) return DashPress(self, element, handled);
    *handled = 1;
    FtpScreen();
    return 0;
}

// ---- patching ----
__declspec(naked) static void InvalidateLine(void*)
{
    __asm {
        icbi r0, r3
        blr
    }
}

struct Patch { DWORD at, original; void* hook; };

// The last entry raises the list's item count from 8 to 9, after every hook is in place.
static const Patch kPatches[] = {
    { 0x9220CEDC, 0x4BFFFF84, (void*)TextHook },
    { 0x9220F084, 0x4BFFE3CC, (void*)SelectHook },
    { 0x9220F0D0, 0x4BFFE380, (void*)SelectHook },
    { 0x9220E668, 0x4BFFEDE9, (void*)SelectHook },
    { 0x9220F0F4, 0x4BFFF72C, (void*)PressHook },
    { 0x9220D254, 0x38A00008, NULL },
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
    return true;
}

// The plugin outlives titles, so watch for 9199's dash being launched (again).
static DWORD WINAPI Watch(LPVOID)
{
    LARGE_INTEGER delay;
    delay.QuadPart = -5000000;      // 500 ms
    for (;;) {
        if (DashIsStock()) {
            for (int i = 0; i < PATCHES; ++i) {
                const Patch& patch = kPatches[i];
                DWORD word = 0x38A00009;    // li r5, 9
                if (patch.hook)             // b / bl to the hook, keeping the link bit
                    word = 0x48000000 | (((DWORD)patch.hook - patch.at) & 0x03FFFFFC) | (patch.original & 1);
                Poke(patch.at, word);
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
