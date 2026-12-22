// signin.xex 9199 on xam 17559. It writes no profile and no content: XamUserLogon(Ex) and one bit of the console's settings
// ("connect to Xbox LIVE", 3/12, only after the player said yes; 17559's createprofile makes the same call).
// Log: E9000030 opened {flags, panes << 16 | user}, 31 logon {flags, result}, 32 logon failed {error}, 33 done {error, 1627 or 0}.

static bool g_askPassword;      // Live wants the password again: only 17559's page can ask for it, so it opens from now on

// Same structure in both (4 x {xuid, 380 bytes of account, device} = 4 x 392) and same flags. 17559's page always adds
// 0x100000 (xam checks the Windows Live ID, with the stored password; without it xam also refuses an account whose password
// was set for this logon) and 0x20000 (Live errors come back). The second isn't added: 9199 finds out itself (90105CC0).
static int SigninLogon(const void* users, DWORD flags, void* overlapped)
{
    if ((flags & 0x420) == 0x420) flags |= 0x100000;
    int r = ((int (*)(const void*, DWORD, void*))0x816D7D40)(users, flags, overlapped);
    LogNotify(0xE9000031, flags, r);
    return r;
}
static int SigninLogonXuids(const ULONGLONG* xuids, DWORD flags, void* overlapped)     // 424: guests, 23: leave Live
{
    int r = ((int (*)(const ULONGLONG*, DWORD, void*))0x816D7D38)(xuids, flags, overlapped);
    LogNotify(0xE9000031, flags, r);
    return r;
}
// The three that xam lets through for the password (8199C838) and 17559's page asks again for (901184E0). The profile is
// signed in without Live by then; 9199's page says so and offers the connection test.
static int SigninError(const void* overlapped)
{
    int r = ((int (*)(const void*))0x81722390)(overlapped);
    if (r == (int)0x80151011 || r == (int)0x80151012 || r == (int)0x80151103) g_askPassword = true;
    LogNotify(0xE9000032, r, g_askPassword);
    return r;
}
// A page that can't open completes the request itself (90105344) before 17559's page is opened for the same request, which would
// complete it a second time, when the caller's memory may be gone. If that one fails too, xam completes it (816C95B8).
static int SigninDone(void* overlapped, DWORD result, DWORD error, DWORD length)
{
    bool opening = result == 1627 && error == 1627 && !*(const DWORD*)0x81AA2100;
    LogNotify(0xE9000033, error, opening ? 0xFFFFFFFF : result);
    return opening ? 0 : ((int (*)(void*, DWORD, DWORD, DWORD))0x816A2588)(overlapped, result, error, length);
}
// 17559 lost the overlapped here and waits for the answer. The message behind it still has it
static int SigninTenure(DWORD user, void* a, void* b, void* c, void* overlapped)
{
    struct { ULONGLONG xuid; DWORD user; void *a, *b, *c; } p = { 0, user, a, b, c };
    if (!a || !b || !c) return (int)0x80070057;
    int r = ((int (*)(DWORD, DWORD, ULONGLONG*))0x816D8590)(user, 2, &p.xuid);
    return r < 0 ? r : ((int (*)(DWORD, DWORD, void*, void*, DWORD))0x816A2F80)(0xFE, 0x2300B, overlapped, &p, sizeof(p));
}
// Bit 31 makes the page ask the server for the account's notices (request 62D). Its answer has another layout and is larger
// (556 bytes, the page has 346), and a request that can't start would sign everybody out of Live (90104898): never asked.
static DWORD SigninUserFlags(ULONGLONG) { return 0; }
static int SigninTerms(DWORD user) { return ((int (*)(DWORD, DWORD))0x816C5078)(user, 0); }                 // 17559 has more arguments
static int SigninPayment(DWORD user) { return ((int (*)(DWORD, DWORD, void*, DWORD))0x816C4FE8)(user, 0, NULL, 0); }

static const Shim kSignin[] = {
    { 422, (void*)SetLaunchData }, { 501, (void*)SigninDone }, { 523, (void*)SigninLogonXuids }, { 534, (void*)SigninUserFlags },
    { 548, (void*)SigninLogon }, { 599, (void*)LaunchImage }, { 958, (void*)SigninTerms }, { 963, (void*)SigninTenure },
    { 1082, (void*)SigninError }, { 1600, (void*)FindPackage }, { 1704, (void*)SigninPayment },
};

// 17559: {tracking id, user, panes, flags, overlapped}   9199: {user, panes, flags, overlapped}
static const DWORD* OpenSignin(const DWORD* p, DWORD*)
{
    if (!p) return No;
    LogNotify(0xE9000030, p[3], p[2] << 16 | (p[1] & 0xFFFF));
    if (g_askPassword || (p[2] != 1 && p[2] != 2 && p[2] != 4)) return No;
    if (p[3] & ~0x1FFF0003) return No;                      // 8 is Kinect, 4 and 40000000 (no pane at all) are 17559's own
    if (((int (*)())0x8168AF28)()) return No;               // XamIsDataCenterMode
    return p + 1;
}
