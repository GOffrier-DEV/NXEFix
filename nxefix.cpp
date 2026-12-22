// DashLaunch plugin: keeps the Guide working under the 9199 dash on a 17559 system.
// 9199 passes XamSetDashContext a value that 17559's xam treats as "Guide disabled".
#include <xtl.h>
#include "plugin.h"

typedef struct { WORD Major, Minor, Build, Qfe; } KRNL_VERSION;
extern "C" KRNL_VERSION *XboxKrnlVersion;

#define SETDASHCONTEXT ((DWORD *)0x816E1680) // xam 17559

// Replaces the value 7 with 0 for the one place of dash.xex 9199 that passes it (922ECE34, the welcome of the first run), then runs
// the four overwritten instructions. By its return address: 17559's own dash, at the same base, passes 7 at 92300DCC and means it.
static __declspec(naked) void SetDashContextHook()
{
    __asm {
        cmpwi r3, 7
        bne run
        mflr r11
        lis r12, 0x922E
        ori r12, r12, 0xCE38
        cmplw r11, r12
        bne run
        li r3, 0
    run:
        mflr r12
        stw r12, -8(r1)
        std r31, -16(r1)
        stwu r1, -96(r1)
        lis r11, 0x816E
        ori r11, r11, 0x1690
        mtctr r11
        bctr
    }
}

static __declspec(naked) void InvalidateLine(void *p)
{
    __asm {
        icbi r0, r3
        blr
    }
}

BOOL APIENTRY DllMain(HANDLE hModule, DWORD reason, LPVOID reserved)
{
    DWORD *f = SETDASHCONTEXT;
    DWORD hook = (DWORD)SetDashContextHook;

    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;

    // Only touch the exact function this was written against.
    if (XboxKrnlVersion->Build != 17559 ||
        f[0] != 0x7D8802A6 || f[1] != 0x9181FFF8 ||
        f[2] != 0xFBE1FFF0 || f[3] != 0x9421FFA0)
        return FALSE;

    f[0] = 0x3D600000 | (hook >> 16);    // lis r11, hook@h
    f[1] = 0x616B0000 | (hook & 0xFFFF); // ori r11, r11, hook@l
    f[2] = 0x7D6903A6;                   // mtctr r11
    f[3] = 0x4E800420;                   // bctr
    // The 16 bytes sit in one cache line: write it back, then drop the stale code.
    __dcbst(0, f);
    __sync();
    InvalidateLine(f);
    __sync();
    __emit(0x4C00012C);                  // isync
    DashStartPatcher();
    NotifyLogStart();
    return TRUE;
}
