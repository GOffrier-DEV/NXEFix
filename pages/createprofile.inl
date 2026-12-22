// createprofile.xex 9199 on xam 17559: creating a profile and what follows. Recovering and joining Live stay with 17559's.
// Log: E9000034 opened {what, user}, 35 the profile is being written {result, device}.

// Patched in at 90103AB0 with the scene in r3: there 9199 restarts into its dashboard's sign up (command 1), which 17559
// moved to Guide.AccountRecovery.xex. The page closes when that comes back, as it does after the avatar program (901067D0).
static int CreateLaunchTitle(DWORD path, DWORD a, DWORD b, DWORD c)
{
    if (!path) return ((int (*)(DWORD, DWORD, DWORD, DWORD))0x816A0D70)(path, a, b, c);
    BYTE* page = *(BYTE**)0x9010E4E4;
    page[0x90] = 0;
    int r = ((int (*)(DWORD, DWORD))0x816C3628)(*(DWORD*)(page + 0x48), 0);     // XamShowLiveSignupUI
    if (r) (*(void (***)(void*, DWORD, DWORD))page)[0x2C / 4](page, 0, 0);      // refused: close, as 90104A28 does when done
    return r;
}
static int CreateDevice(DWORD user, DWORD type, DWORD flags, ULONGLONG bytes, DWORD* device, void* overlapped)
{
    return ((int (*)(DWORD, DWORD, DWORD, ULONGLONG, DWORD*, void*))0x816C5300)(user, type, flags | 0x40000, bytes, device, overlapped);    // no cloud
}
static int CreateWrite(DWORD flags, DWORD device, ULONGLONG xuid, const void* account, const void* settings, void* a, void* b, HANDLE* task)
{
    int r = ((int (*)(DWORD, DWORD, ULONGLONG, const void*, const void*, void*, void*, HANDLE*))0x816DC468)
        (flags, device, xuid, account, settings, a, b, task);
    LogNotify(0xE9000035, r, device);
    return r;
}

static const Shim kCreateProfile[] = {
    { 421, (void*)CreateLaunchTitle }, { 422, (void*)SetLaunchData }, { 560, (void*)CreateWrite }, { 599, (void*)LaunchImage },
    { 715, (void*)CreateDevice }, { 1600, (void*)FindPackage }, KEYBOARD,
};

// 17559: {user, what, 0, 0, e-mail ..} of 0x88 bytes, nothing in front   9199: the first 0x10 of them
static const DWORD* OpenCreateProfile(const DWORD* p, DWORD* r)
{
    LogNotify(0xE9000034, p ? p[1] : 0xFFFFFFFF, p ? p[0] : 0);
    if (!p) return p;                                       // from the sign in page: create
    if (p[1] != 0 && p[1] != 5 && p[1] != 6) return No;     // 1, 3: join, 2: recover, 7..14: new. All go through 17559's recovery
    r[0] = p[0]; r[1] = p[1];
    return r;
}
