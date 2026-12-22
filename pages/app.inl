// Three places where xam 17559 itself does something else than 9199's around a page. Included by guide.cpp before the hooks.

// ---- the half panel growing to a full one (named frame "HalfToFull" of the frame, xam 81693F78 and 81693F9C) ----
// Both xams start it when a scene with another OpenType is made. Within one program (the Guide's Quick Launch, Preferences) the old
// scene is still there and folds away in the first 20 frames: 9199's keys. A program's own first page is alone in there: "HalfToFullNew",
// the same with 17559's keys for the page, or it would show, vanish and show again (guide\frame.py).
static int FrameName(HANDLE scene, const WCHAR* name, int* frame)       // asked for the start, then for the "End.."
{
    static bool own;
    int (*find)(HANDLE, const WCHAR*, int*) = (int (*)(HANDLE, const WCHAR*, int*))0x817BDDE8;
    bool end = !wcsncmp(name, L"End", 3);
    if (!end) own = g_framed && g_opening;
    if (own && !wcscmp(end ? name + 3 : name, L"HalfToFull")) {
        int r = find(scene, end ? L"EndHalfToFullNew" : L"HalfToFullNew", frame);
        if (r >= 0 && *frame > 0) return r;
        own = false;                        // an older skin.xex
    }
    return find(scene, name, frame);
}

// ---- pages for somebody who isn't connected to Xbox LIVE (xam 816C1774, in the function that opens the online ones) ----
// 17559 refuses there. 9199 (81914F28 and the ones after it, 819153B8, 819173E0..) opened them, only without a panel in advance,
// and the page says it itself. For the pages of 9199 only.
static bool HasPage(const char* file)
{
    if (!g_ready || !Allowed()) return false;
    for (int i = 0; i < PAGES; i++) if (!strcmp(kPages[i].file, file)) return g_there[i] && g_failed[i] < 2 && Enough(&kPages[i]);     // as Find() asks next
    return false;
}
#define NO_PANEL 16
static int SigninGate(DWORD user, DWORD message)            // 2: connected
{
    int state = ((int (*)(DWORD))0x816DD118)(user);         // 528 XamUserGetSigninState
    const char* file = message == 0x21002 || message == 0x21016 || message == 0x21017 ? "friends" :
        message == 0x21006 ? "quickchat" : message == 0x21009 ? "feedback" : NULL;
    if (state == 2 || user > 3 || !file || !HasPage(file)) return state;
    bool online = message != 0x21006 && ((int (*)(DWORD))0x816DAA60)(user);         // 545 XamUserIsOnlineEnabled
    return online ? 2 : 2 | NO_PANEL;
}
static __declspec(naked) void SigninGateHook()              // r3 the user, r29 the message, r30 the panel (2 full, 0 the page decides)
{
    __asm {
        mflr r12
        stw r12, -8(r1)
        stwu r1, -0x60(r1)
        mr r4, r29
        bl SigninGate
        cmpwi r3, 18
        bne done
        li r30, 0
        li r3, 2
    done:
        addi r1, r1, 0x60
        lwz r12, -8(r1)
        mtlr r12
        blr
    }
}

// ---- the typeface of a toast while nothing is open ----
// xam's step for the toasts (816AB2A8), once per frame on the Guide's thread. 0: none is there or waiting any more
static int ToastStep(void* toasts, BOOL draw)
{
    int busy = ((int (*)(void*, BOOL))0x816AB2A8)(toasts, draw);
    if (!busy && g_toastFont) {
        g_toastFont = false;
        if (!g_framed) Font(false);         // its index is only in memory while something has the font
    }
    return busy;
}
