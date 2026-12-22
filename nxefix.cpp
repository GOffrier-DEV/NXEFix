// DashLaunch plugin for the 9199 dash on a 17559 system. What it does and which file does it: README.md.
// Here: the start, what puts hooks into xam, and the first hook: 9199 passes XamSetDashContext a value that 17559's xam treats as "Guide disabled".
#include <xtl.h>
#include "plugin.h"
#include "music.h"                          // XamPut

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

// xam is out of reach of a branch from here: each hook gets a jump of 16 bytes at stubs, in the unused end of xam's last code page.
// In use: 81A7F000 music.cpp, F400 guide.cpp, F600 and F700 gamelib.inl, F800 cdinfo.cpp
void XamJump(DWORD at, const void* to)
{
    XamPut(at, 0x3D600000 | ((DWORD)to >> 16));         // lis r11, to@h
    XamPut(at + 4, 0x616B0000 | ((DWORD)to & 0xFFFF));  // ori r11, r11, to@l
    XamPut(at + 8, 0x7D6903A6);                         // mtctr r11
    XamPut(at + 12, 0x4E800420);                        // bctr
}
bool XamHooks(const XamHook* hooks, int count, DWORD stubs)
{
    int i;
    for (i = 0; i < count; i++) if (*(const DWORD*)(hooks[i].at & ~3) != hooks[i].original) return false;
    for (i = 0; i < count * 4; i++) if (((const DWORD*)stubs)[i]) return false;
    for (i = 0; i < count; i++) XamJump(stubs + i * 16, hooks[i].to);
    for (i = 0; i < count; i++) {           // a call stays a call (bl); a function's first instruction becomes a jump
        const DWORD at = hooks[i].at & ~3, was = hooks[i].original;
        XamPut(at, 0x48000000 | ((stubs + i * 16 - at) & 0x03FFFFFC) | (was >> 26 == 18 ? was & 1 : hooks[i].at & MAKE_CALL));
    }
    return true;
}

// Over four instructions of xam that sit in one cache line: write it back, then drop the stale code.
void PatchJump(DWORD* f, const void* to)
{
    f[0] = 0x3D600000 | ((DWORD)to >> 16);      // lis r11, to@h
    f[1] = 0x616B0000 | ((DWORD)to & 0xFFFF);   // ori r11, r11, to@l
    f[2] = 0x7D6903A6;                          // mtctr r11
    f[3] = 0x4E800420;                          // bctr
    __dcbst(0, f);
    __sync();
    InvalidateLine(f);
    __sync();
    __emit(0x4C00012C);                         // isync
}

// For code that reads what is in a file. Should it crash on one, only that file is lost: the dash would end, and again at each start, as it finds
// the same file. Only for bad addresses in code of ours: a crash inside xam or the kernel may leave a lock of theirs taken, so it goes its way
// as before. And only for what Microsoft's compiler made: codec\obj and cdrip.xex have no .pdata, the kernel finds no way out of them.
extern "C" const BYTE __ImageBase;
#define IMAGE 0x60000                       // more than the plugin has; nothing else is behind it
static int Crashed(const EXCEPTION_RECORD* e)
{
    const DWORD at = (DWORD)e->ExceptionAddress;
    if (e->ExceptionCode != STATUS_ACCESS_VIOLATION || at - (DWORD)&__ImageBase >= IMAGE) return EXCEPTION_CONTINUE_SEARCH;
    LogNotify(0xE6000008, at, e->ExceptionInformation[1]);
    return EXCEPTION_EXECUTE_HANDLER;
}
int Guarded(Reader read, void* a, void* b)
{
    __try { return read(a, b); }
    __except (Crashed((GetExceptionInformation())->ExceptionRecord)) { return 0; }
}

BOOL APIENTRY DllMain(HANDLE hModule, DWORD reason, LPVOID reserved)
{
    DWORD *f = SETDASHCONTEXT;

    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;

    // Only touch the exact function this was written against.
    if (XboxKrnlVersion->Build != 17559 ||
        f[0] != 0x7D8802A6 || f[1] != 0x9181FFF8 ||
        f[2] != 0xFBE1FFF0 || f[3] != 0x9421FFA0)
        return FALSE;

    PatchJump(f, (void*)SetDashContextHook);
    DashStartPatcher();
    NotifyLogStart();
    return TRUE;
}
