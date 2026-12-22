// Hooks XNotifyBroadcast: feeds the Live status to the sign-in retry (dashftp.cpp) and keeps a boot log in memory
// (tick, id, parameter, caller), to be read over XBDM. Ids 0xEnnnnnnn are the plugin's own.
#include <xtl.h>
#include <ppcintrinsics.h>
#include "plugin.h"

// Another plugin already hooks XNotifyBroadcast's first instructions, so patch further in:
// the four instructions at +0x14 (bl KeEnterCriticalRegion, stw r31, lis, addi) are replaced by a jump.
#define SITE ((DWORD*)0x816A93DC)
#define KEENTER 0x81A722D4          // KeEnterCriticalRegion
#define RESUME  0x816A93EC

struct Entry { DWORD tick, id, param, caller; };
#define MAXLOG 224                      // with 256 the plugin's data needs one page of 4 KB more
static Entry g_log[MAXLOG];
static volatile LONG g_count;

extern "C" void LogNotify(DWORD id, DWORD param, DWORD caller)
{
    if (id == 0x02000001) LiveStatus(param);
    if (id == 0x8A000006) LibraryDatabaseChanged();
    LONG i;                             // threads of several cores come here at once: each gets a place of its own
    do if ((i = g_count) >= MAXLOG) return; while (InterlockedCompareExchange(&g_count, i + 1, i) != i);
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

static __declspec(naked) void InvalidateLine(void* p)
{
    __asm {
        icbi r0, r3
        blr
    }
}

void NotifyLogStart()
{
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
}
