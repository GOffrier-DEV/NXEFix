// What xam 17559 draws itself, with 9199's looks: toasts and message boxes. Included by guide.cpp behind Reframe().
// The files are the section "toast" of toast.xex, which stays in memory.

// ---- toasts ----
// xam 816AA470 makes every toast from its notify.xur: a scene with one control, whose visual "scr_Notification" is all there
// is to see. 9199 did the same (81900790) with the same names, sizes and frames in it. So: 9199's scene, its visual
// under a prefix of our own (OfToast: xam also finds the visual's own pictures, the logo, by that), the images of its table and its wording. The visual is loaded with the first toast and stays.
// Type 47 keeps 17559's text (9199's is the Chinese notice), the types that are new since then keep 17559's image and text.
#define TOASTS 0x815F82B0                   // xam's table of 59 types: {type, image, text, command}
#define TOAST_COUNT 59
static const WCHAR kToastVisual[] = L"nxt_scr_Notification";
static const WCHAR* const kToastImages[] = {
    L"friend_invite.png", L"friend_request.png", L"generic.png", L"MultiPending.png", L"signed_out.png", L"signed_in.png", L"signed_in_live.png",
    L"chat.png", L"connection_lost.png", L"download_complete.png", L"song_playing.png", L"ico_32x_prefPlayW.png", L"ico_32x_avoidW.png",
    L"fileComplaint_hamr1_32.png", L"ico_32x_mu.png", L"ico_32x_controller.png", L"Achievement.png", L"playtimer.png", L"party.png", L"AvatarAward.png",
};
static const struct { BYTE type, image; } kToastTypes[] = {         // xam 9199 81872EB8
    { 1, 0 }, { 2, 1 }, { 3, 2 }, { 5, 3 }, { 6, 4 }, { 7, 5 }, { 8, 6 }, { 9, 5 }, { 10, 7 }, { 11, 8 }, { 12, 9 }, { 13, 10 }, { 14, 11 }, { 15, 12 },
    { 16, 13 }, { 17, 7 }, { 18, 14 }, { 19, 15 }, { 20, 7 }, { 21, 7 }, { 22, 2 }, { 24, 7 }, { 27, 16 }, { 29, 7 }, { 31, 9 }, { 32, 9 }, { 33, 9 },
    { 34, 5 }, { 35, 2 }, { 36, 9 }, { 39, 16 }, { 45, 17 }, { 46, 8 }, { 47, 2 }, { 49, 18 }, { 50, 18 }, { 51, 18 }, { 52, 18 }, { 53, 18 }, { 55, 9 },
    { 56, 18 }, { 57, 18 }, { 58, 18 }, { 59, 16 }, { 60, 19 }, { 61, 18 }, { 62, 14 },
};
static const WORD kToastTexts[] = { 63, 117, 118, 112, 288, 131, 73, 133, 129, 128, 132, 134, 130, 65, 151 };     // 17559's numbers, in Toast.xus' order
static WCHAR g_toastPaths[COUNT(kToastImages)][52];     // "section://XXXXXXXX,toast#fileComplaint_hamr1_32.png"
static DWORD g_toastWas[TOAST_COUNT];
static bool g_toasts;                       // 9199's now
static bool g_toastFont;                    // the typeface is 9199's for a toast alone: ToastStep puts it back

static void ToastLook(bool ours)            // on xam's toast thread only
{
    if (g_toasts == ours) return;
    for (int i = 0; i < TOAST_COUNT; i++) {
        DWORD* entry = (DWORD*)(TOASTS + 16 * i);
        for (int k = 0; k < COUNT(kToastTypes); k++) if (kToastTypes[k].type == entry[0]) {
            WCHAR* path = g_toastPaths[kToastTypes[k].image];
            if (!path[0]) DynamicLocator(0, g_toastModule, L"toast", kToastImages[kToastTypes[k].image], path, 52);
            if (!g_toastWas[i]) g_toastWas[i] = entry[1];
            XamPut((DWORD)(entry + 1), ours ? (DWORD)path : g_toastWas[i]);
        }
    }
    g_toasts = ours;
}
static bool ToastVisual()
{
    static bool failed;
    RtlEnterCriticalSection((RTL_CRITICAL_SECTION*)0x81ACA17C);     // xam's list of visuals: XuiUninit empties it
    int there = ((int (*)(void*, const WCHAR*))0x817DE7B8)((void*)0x81ACA26C, kToastVisual);
    RtlLeaveCriticalSection((RTL_CRITICAL_SECTION*)0x81ACA17C);
    if (there >= 0 || failed) return there >= 0;
    WCHAR file[64];
    DynamicLocator(0, g_toastModule, L"toast", L"toast.xur", file, 64);
    int r = ((int (*)(const WCHAR*, const WCHAR*))0x817C62C0)(file, L"nxt_");
    failed = r < 0;
    LogNotify(0xE9000020, r, 0);
    return r >= 0;
}
static HANDLE g_toastScene;
static volatile DWORD g_toastMaker;         // the thread that is making it
static bool OfToast(HANDLE object)
{
    if (g_toastMaker == GetCurrentThreadId()) return true;
    for (int depth = 0; g_toastScene && object && depth < 8; depth++) {
        if (object == g_toastScene) return true;
        HANDLE parent = NULL;
        if (((int (*)(HANDLE, HANDLE*))0x817BCC38)(object, &parent) < 0) break;
        object = parent;
    }
    return false;
}
// First thing in SceneCreate(). False: go on with xam's file
static bool ToastScene(const WCHAR* base, const WCHAR* file, void* init, HANDLE* scene, int* result)
{
    if (!file || base || !wcsstr(file, L"notify.xur")) return false;
    if (g_ready && g_toastModule && Allowed() && ToastVisual()) {
        WCHAR ours[64];
        const DWORD* hud = (const DWORD*)0x81AA20E0;        // xam's Guide: +00 what it does, +40 the program, +A8 in sight
        if (!hud[0] && !hud[0x40 / 4] && !hud[0xA8 / 4]) { g_toastFont = true; Font(true); }
        DynamicLocator(0, g_toastModule, L"toast", L"notify.xur", ours, 64);
        g_toastMaker = GetCurrentThreadId();
        *result = ((int (*)(const WCHAR*, const WCHAR*, void*, DWORD, DWORD, HANDLE*))0x817C47D8)(NULL, ours, init, 0, 0, scene);
        g_toastMaker = 0;
        if (*result >= 0) { g_toastScene = *scene; ToastLook(true); return true; }
    }
    ToastLook(false);
    return false;
}
// xam 816AA664, 816AA6A4, 816AA784 (only the toast's own questions for a text)
static const WCHAR* ToastText(DWORD number)
{
    static void* table;
    static DWORD language;                  // of the table
    static bool failed;
    for (int i = 0; g_toasts && !failed && i < COUNT(kToastTexts); i++) {
        if (kToastTexts[i] != number) continue;
        if (table && language != Language()) {
            ((void (*)(void*))0x817BE048)(table);
            table = NULL;
        }
        if (!table) {
            language = Language();
            WCHAR file[64];
            DynamicLocator(0, g_toastModule, L"toast", L"Toast.xus", file, 64);
            failed = ((int (*)(const WCHAR*, void**))0x817C18E0)(file, &table) < 0 || !table;
        }
        const WCHAR* text = failed ? NULL : ((const WCHAR* (*)(void*, DWORD))0x817BE098)(table, i);
        if (text) return text;
    }
    return ((const WCHAR* (*)(DWORD))0x816E0BF0)(number);
}

// ---- message boxes ----
// xam 816923FC: the error, warning and alert icons. Their fourth, "information", is new in 17559.
static int IconLocator(const WCHAR* name, WCHAR* to, DWORD room)
{
    if (g_framed && g_toastModule && !wcsstr(name, L"information")) return DynamicLocator(0, g_toastModule, L"toast", name, to, room);
    return ((int (*)(const WCHAR*, WCHAR*, DWORD))0x816C8C30)(name, to, room);
}
// The Guide's page 1 writes the button through the caller's pointer (913EDFB4), which may be NULL since 17559.
// In GuideProc, after 80000004 went well (new or as it was):
static void MessageBoxResult()
{
    static DWORD nobody[4];
    BYTE* guide = *(BYTE**)(BASE + 0x23F70);
    if (guide && *(DWORD*)(guide + 0x4C) == 1 && !*(DWORD*)(guide + 0x980)) *(DWORD**)(guide + 0x980) = nobody;
}
