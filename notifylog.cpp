// Boot diagnostics: logs every XNotifyBroadcast (tick, id, parameter, caller) to HDD:\notify.log.
#include <xtl.h>
#include <ppcintrinsics.h>
#include "plugin.h"

struct KSTR { USHORT len, max; const char* buf; };
extern "C" {
    void RtlInitAnsiString(KSTR*, const char*);
    LONG ObCreateSymbolicLink(KSTR*, KSTR*);
    LONG KeDelayExecutionThread(int, int, LARGE_INTEGER*);
    DWORD ExCreateThread(HANDLE*, DWORD, DWORD*, void*, LPTHREAD_START_ROUTINE, void*, DWORD);
}

// Another plugin already hooks XNotifyBroadcast's first instructions, so patch further in:
// the four instructions at +0x14 (bl KeEnterCriticalRegion, stw r31, lis, addi) are replaced by a jump.
#define SITE ((DWORD*)0x816A93DC)
#define KEENTER 0x81A722D4          // KeEnterCriticalRegion
#define RESUME  0x816A93EC

struct Entry { DWORD tick, id, param, caller; };
#define MAXLOG 1024
static Entry g_log[MAXLOG];
static volatile LONG g_count;

extern "C" void LogNotify(DWORD id, DWORD param, DWORD caller)
{
    if (id == 0x02000001) LiveStatus(param);
    LONG i = g_count;
    if (i >= MAXLOG) return;
    g_count = i + 1;
    g_log[i].tick = GetTickCount();
    g_log[i].id = id;
    g_log[i].param = param;
    g_log[i].caller = caller;
}

// At the site r31 is the notification id, r29 the parameter, and the caller's lr sits at 0x78(r1).
static __declspec(naked) void BroadcastHook()
{
    __asm {
        stwu r1, -0x70(r1)
        mflr r12
        stw r12, 0x50(r1)
        mr r3, r31
        mr r4, r29
        lwz r5, 0xE8(r1)
        bl LogNotify
        lwz r12, 0x50(r1)
        mtlr r12
        addi r1, r1, 0x70
        lis r11, 0x81A7
        ori r11, r11, 0x22D4
        mtctr r11
        bctrl                           // the displaced bl KeEnterCriticalRegion
        stw r31, 0x50(r1)
        lis r11, 0x81AA
        addi r31, r11, 0x06F4
        lis r11, 0x816A
        ori r11, r11, 0x93EC
        mtctr r11
        bctr
    }
}

// Calls into the dash's sign-in / navigation code are logged as id 0xD0nn00aa (nn the site, aa the second
// argument), param the first argument, caller the return address. Each stub logs, then runs the
// instruction it displaced from the function entry and continues at entry + 4.
extern "C" void LogCall(DWORD site, DWORD lr, DWORD a0, DWORD a1)
{
    LogNotify(0xD0000000 | (site << 16) | (a1 & 0xFF), a0, lr);
}

// sub_92141DA0: sign-in changed reload
static __declspec(naked) void StubSignIn()
{
    __asm {
        stwu r1, -0x70(r1)
        mflr r0
        stw r0, 0x50(r1)
        stw r3, 0x54(r1)
        stw r4, 0x58(r1)
        stw r5, 0x5C(r1)
        mr r5, r3
        mr r6, r4
        mr r4, r0
        li r3, 1
        bl LogCall
        lwz r0, 0x50(r1)
        mtlr r0
        lwz r3, 0x54(r1)
        lwz r4, 0x58(r1)
        lwz r5, 0x5C(r1)
        addi r1, r1, 0x70
        mflr r12
        lis r11, 0x9214
        ori r11, r11, 0x1DA4
        mtctr r11
        bctr
    }
}

// sub_92141830: pending navigation completes
static __declspec(naked) void StubNavDone()
{
    __asm {
        stwu r1, -0x70(r1)
        mflr r0
        stw r0, 0x50(r1)
        stw r3, 0x54(r1)
        stw r4, 0x58(r1)
        stw r5, 0x5C(r1)
        mr r5, r3
        mr r6, r4
        mr r4, r0
        li r3, 2
        bl LogCall
        lwz r0, 0x50(r1)
        mtlr r0
        lwz r3, 0x54(r1)
        lwz r4, 0x58(r1)
        lwz r5, 0x5C(r1)
        addi r1, r1, 0x70
        mflr r12
        lis r11, 0x9214
        ori r11, r11, 0x1834
        mtctr r11
        bctr
    }
}

// dash_293c: scene switch
static __declspec(naked) void StubScene1()
{
    __asm {
        stwu r1, -0x70(r1)
        mflr r0
        stw r0, 0x50(r1)
        stw r3, 0x54(r1)
        stw r4, 0x58(r1)
        stw r5, 0x5C(r1)
        mr r5, r3
        mr r6, r4
        mr r4, r0
        li r3, 3
        bl LogCall
        lwz r0, 0x50(r1)
        mtlr r0
        lwz r3, 0x54(r1)
        lwz r4, 0x58(r1)
        lwz r5, 0x5C(r1)
        addi r1, r1, 0x70
        li r5, 0xFF
        lis r11, 0x921F
        ori r11, r11, 0x4E8C
        mtctr r11
        bctr
    }
}

// dash_294a: scene switch
static __declspec(naked) void StubScene2()
{
    __asm {
        stwu r1, -0x70(r1)
        mflr r0
        stw r0, 0x50(r1)
        stw r3, 0x54(r1)
        stw r4, 0x58(r1)
        stw r5, 0x5C(r1)
        mr r5, r3
        mr r6, r4
        mr r4, r0
        li r3, 4
        bl LogCall
        lwz r0, 0x50(r1)
        mtlr r0
        lwz r3, 0x54(r1)
        lwz r4, 0x58(r1)
        lwz r5, 0x5C(r1)
        addi r1, r1, 0x70
        mflr r12
        lis r11, 0x921F
        ori r11, r11, 0x69D4
        mtctr r11
        bctr
    }
}

struct CallSite { DWORD at, original; void* stub; };
static const CallSite kSites[] = {
    { 0x92141DA0, 0x7D8802A6, (void*)StubSignIn },
    { 0x92141830, 0x7D8802A6, (void*)StubNavDone },
    { 0x921F4E88, 0x38A000FF, (void*)StubScene1 },
    { 0x921F69D0, 0x7D8802A6, (void*)StubScene2 },
};

static __declspec(naked) void InvalidateLine(void* p)
{
    __asm {
        icbi r0, r3
        blr
    }
}

static char* Hex(char* p, DWORD v)
{
    for (int s = 28; s >= 0; s -= 4) *p++ = "0123456789ABCDEF"[(v >> s) & 15];
    return p;
}

extern "C" {
    BOOL MmIsAddressValid(void*);
    DWORD MmQueryAddressProtect(void*);
    void MmSetAddressProtect(void*, DWORD, DWORD);
}

// The dash's boot state, logged on change as id 0xE000000n (n the index here), param the new value.
static const DWORD kWatch[] = {
    0x92800F7C,     // DashLoading state: 1 logon queue, 2 channels, 3 embedded page, 4 homepage.xml, 5 done
    0x92800F60,     // logon queue flush status (997 while pending)
    0x92828BF4,     // channel manager state
    0x92828CEC,     // Live flag
    0x92828CF0,     // homepage.xml failed, use the embedded page
};
extern "C" char* ExLoadedImageName;
static void WatchBoot()
{
    // running image, id 0xE3000000: param the first 4 characters of the file name, caller the last 4 before it
    static DWORD image, dir;
    char* name = ExLoadedImageName;
    if (MmIsAddressValid(name) && name[0]) {
        int slash = 0;
        for (int i = 0; i < 255 && name[i]; i++) if (name[i] == '\\') slash = i;
        DWORD f = 0, d = 0;
        for (int i = 1; i <= 4; i++) f = f << 8 | (BYTE)name[slash + i];
        for (int i = slash > 4 ? slash - 4 : 0; i < slash; i++) d = d << 8 | (BYTE)name[i];
        if (f != image || d != dir) { image = f; dir = d; LogNotify(0xE3000000, f, d); }
    }
    static DWORD last[5];
    for (int i = 0; i < 5; i++) {
        if (!MmIsAddressValid((void*)kWatch[i])) continue;
        DWORD v = *(volatile DWORD*)kWatch[i];
        if (v != last[i]) { last[i] = v; LogNotify(0xE0000000 | i, v, 0); }
    }
}

static DWORD WINAPI Hooker(LPVOID)
{
    LARGE_INTEGER delay;
    delay.QuadPart = -100000;       // 10 ms; also re-hooks when the dash is loaded again
    for (;;) {
        for (int i = 0; i < 4; i++) {
            void* p = (void*)kSites[i].at;
            if (!MmIsAddressValid(p) || *(DWORD*)p != kSites[i].original) continue;
            DWORD protect = MmQueryAddressProtect(p);
            MmSetAddressProtect(p, 4, PAGE_READWRITE);
            *(volatile DWORD*)p = 0x48000000 | (((DWORD)kSites[i].stub - kSites[i].at) & 0x03FFFFFC);
            __dcbst(0, p);
            __sync();
            InvalidateLine(p);
            __sync();
            __emit(0x4C00012C);
            if (protect) MmSetAddressProtect(p, 4, protect);
        }
        WatchBoot();
        KeDelayExecutionThread(0, FALSE, &delay);
    }
}

static DWORD WINAPI Dump(LPVOID)
{
    LARGE_INTEGER delay;
    LONG written = -1;
    KSTR link, device;
    RtlInitAnsiString(&link, "\\??\\PrsmN:");
    RtlInitAnsiString(&device, "\\Device\\Harddisk0\\Partition1");
    ObCreateSymbolicLink(&link, &device);
    delay.QuadPart = -20000000;         // 2 s
    for (;;) {
        KeDelayExecutionThread(0, FALSE, &delay);
        LONG n = g_count;
        if (n == written) continue;
        static char text[MAXLOG * 38];
        char* p = text;
        for (LONG i = 0; i < n; i++) {
            p = Hex(p, g_log[i].tick); *p++ = ' ';
            p = Hex(p, g_log[i].id); *p++ = ' ';
            p = Hex(p, g_log[i].param); *p++ = ' ';
            p = Hex(p, g_log[i].caller); *p++ = '\r'; *p++ = '\n';
        }
        HANDLE f = CreateFileA("PrsmN:\\notify.log", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD done;
            WriteFile(f, text, (DWORD)(p - text), &done, NULL);
            CloseHandle(f);
            written = n;
        }
    }
}

void NotifyLogStart()
{
    HANDLE hookThread;
    DWORD hookId;
    if ((LONG)ExCreateThread(&hookThread, 0x4000, &hookId, NULL, Hooker, NULL, 2 | CREATE_SUSPENDED) >= 0) {
        XSetThreadProcessor(hookThread, 5);     // away from the boot core, or it sees nothing while the dash loads
        SetThreadPriority(hookThread, THREAD_PRIORITY_HIGHEST);
        ResumeThread(hookThread);
    }
    DWORD* f = SITE;
    DWORD hook = (DWORD)BroadcastHook;
    if (f[0] != 0x483C8EF9 || f[1] != 0x93E10050 || f[2] != 0x3D6081AA || f[3] != 0x3BEB06F4) return;
    f[0] = 0x3D600000 | (hook >> 16);   // lis r11, hook@h
    f[1] = 0x616B0000 | (hook & 0xFFFF);
    f[2] = 0x7D6903A6;                  // mtctr r11
    f[3] = 0x4E800420;                  // bctr
    __dcbst(0, f);
    __sync();
    InvalidateLine(f);
    __sync();
    __emit(0x4C00012C);                 // isync
    HANDLE thread;
    DWORD id;
    ExCreateThread(&thread, 0x4000, &id, NULL, Dump, NULL, 2);
}
