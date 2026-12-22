// The Messenger service (app 247) for 9199's pages. In 9199 XMsgr.xex is resident and always answers; xam 17559 answers only
// 200023, 20002B and 20002C (8199B430) and 80004001 to the rest, which Friends takes for its own failure (9011EFE4).
// These are XMsgr's answers for a profile that isn't signed in to Messenger. Addresses: XMsgr.xex 2.0.9199 (dispatcher 91727FF8,
// table 91720778) and xam 17559. Its per-user record is kept only as far as an answer depends on it.
//
#define MESSENGER 247
#define XAM_CALL  ((int (*)(DWORD, DWORD, void*, void*))0x816A2F88)                     // 500
#define XAM_START ((int (*)(DWORD, DWORD, DWORD*, void*, DWORD))0x816A2F80)             // 503
#define XAM_XUID  ((int (*)(DWORD, DWORD, ULONGLONG*))0x816D8590)                       // 522

static struct { bool known; ULONGLONG xuid; int presence; } g_msgUser[4];               // +170, +178, +18C
static DWORD g_msgMain;                     // +574: the profile the service looks after; it starts with the first

// It looks after g_msgMain by itself every 500 ms (917277C8, 91727330), after another one from its first 200001 on.
// A changed profile is forgotten (8000000E, 91727D5C)
static bool MsgKnown(DWORD user)
{
    ULONGLONG xuid = 0;
    if (user > 3 || XAM_XUID(user, 1, &xuid) < 0) return false;
    if (user == g_msgMain) { g_msgUser[user].known = true; g_msgUser[user].xuid = xuid; }
    return g_msgUser[user].known && g_msgUser[user].xuid == xuid;
}
// 91726B50, 91726260: a setting of the profile as 0 or 1. The size is asked for first and has to be "too small" (122)
static int MsgGetSetting(DWORD user, DWORD id, int* value)
{
    __declspec(align(8)) DWORD result[32];
    DWORD size = 0;
    int (*read)(DWORD, DWORD, DWORD, const void*, DWORD, const DWORD*, DWORD*, void*, void*) =
        (int (*)(DWORD, DWORD, DWORD, const void*, DWORD, const DWORD*, DWORD*, void*, void*))0x816B1F28;       // 537
    if (read(0xFFFE07D1, user, 0, NULL, 1, &id, &size, NULL, NULL) != 122 || !size || size > sizeof(result)) return (int)0x80004005;
    if (read(0xFFFE07D1, user, 0, NULL, 1, &id, &size, result, NULL)) return (int)0x80004005;
    *value = ((const DWORD*)result[1])[8] != 0;
    return 0;
}
// 91726388, 91726408: what 538 returns, a Win32 error, goes back as it is
static int MsgSetSetting(DWORD user, DWORD id, bool on)
{
    __declspec(align(8)) DWORD setting[10];
    memset(setting, 0, sizeof(setting));
    setting[2] = user;
    setting[4] = id;                        // no type, as in the original
    setting[8] = on;
    return ((int (*)(DWORD, DWORD, DWORD, const void*, void*))0x816B1968)(0xFFFE07D1, user, 1, setting, NULL);  // 538
}
// 91727088: 0 allowed, 1 not in this region, 2 communication is blocked, 3 a child's or unknown account
static int MsgAllowed(DWORD user, int* why)
{
    BYTE account[380];
    int (*privilege)(DWORD, DWORD, int*) = (int (*)(DWORD, DWORD, int*))0x816DD548;     // 530
    ULONGLONG xuid = 0;
    int region = 1, everyone = 1;
    int r = XAM_XUID(user, 1, &xuid);
    if (r < 0) return r;
    if (!xuid) return (int)0x80004005;
    if (privilege(user, 231, &region) || !region) { *why = 1; return 0; }
    if (privilege(user, 252, &everyone)) { *why = 2; return 0; }
    if (!everyone) {                        // friends only
        if (privilege(user, 251, &everyone) || !everyone) { *why = 2; return 0; }
    }
    if (((int (*)(ULONGLONG, void*, void*))0x816DB950)(xuid, account, NULL)) *why = 3;                  // 565
    else *why = (*(const DWORD*)(account + 0x30) & 0x01000000) && !((int (*)(DWORD))0x816DE1F8)(user) ? 3 : 0;  // 552
    return 0;
}
// 917271B8: signed in to Live, allowed and with a Messenger account (setting 1004003B)
static bool MsgReady(DWORD user)
{
    ULONGLONG xuid;
    int why = 0, account = 0;
    int r = XAM_CALL(252, 0x58003, NULL, NULL);     // 91726D28
    if (r < 0 || r == 0x1510F1 || XAM_XUID(user, 2, &xuid) < 0) return false;
    return MsgAllowed(user, &why) >= 0 && !why && MsgGetSetting(user, 0x1004003B, &account) >= 0 && account;
}

static int MessengerAnswer(DWORD message, DWORD* a)
{
    switch (message) {
    case 0x200001: {                        // 91727E00: sign in or out {user, on, address, password}
        ULONGLONG xuid = 0;
        if (MsgReady(a[0]) && a[1] == 1) {  // a profile with an account: queued, and told in a broadcast that it failed (91727488).
            ((void (*)(DWORD, DWORD))0x816A93C8)(0x8C020003, a[0] << 24);       // Here the servers count as unreachable: ours, not measured
            return 0;
        }
        int r = XAM_XUID(a[0], 1, &xuid);   // 91726DA8 with "off"
        if (r < 0) return r;
        if (a[0] < 4) { g_msgMain = a[0]; g_msgUser[a[0]].known = true; g_msgUser[a[0]].xuid = xuid; }
        return (int)0x80004005;             // nobody was signed in
    }
    case 0x200002:                          // 91726C78: {user, int* state, ULONGLONG* since}
        *(int*)a[1] = 0;
        if (a[2]) *(ULONGLONG*)a[2] = 0;
        return 0;
    case 0x200003:                          // 917280F8: {user, int* presence}
        if (!MsgKnown(a[0])) return (int)0x80004005;
        *(int*)a[1] = g_msgUser[a[0]].presence;
        return 0;
    case 0x200004:                          // 91727968: {user, int* old, presence}
        if (!MsgKnown(a[0])) return (int)0x80004005;
        if (a[1]) *(int*)a[1] = g_msgUser[a[0]].presence;
        g_msgUser[a[0]].presence = a[2];
        return 0;
    case 0x200019: return MsgSetSetting(a[0], 0x1004003B, a[1] == 1);           // 91726388: has an account
    case 0x20001A: {                        // 91726B50: {user, int* account, int* free}
        int r = MsgGetSetting(a[0], 0x1004003B, (int*)a[1]);
        if (a[2]) *(int*)a[2] = 1;          // no other profile is signed in; also written after a failure
        return r;
    }
    case 0x20001B: return MsgSetSetting(a[0], 0x1004003C, a[1] == 1);           // 91726408: signs in by itself
    case 0x20001C: return MsgGetSetting(a[0], 0x1004003C, (int*)a[1]);          // 91726260: {user, int*}
    case 0x20001F: return MsgAllowed(a[0], (int*)a[1]);                         // 91727088: {user, int*}
    case 0x200014: case 0x200020: return (int)0x80004001;                       // 91728738: no such message
    }
    // 200005-200013, 200015-200018, 20001D, 20001E, 200021, 200022 need a signed-in user: 917281D8, 917282C4. Nothing is written
    return message > 0x200004 && message < 0x200023 ? (int)0x800708CA : (int)0x80004001;
}

static bool MsgOurs(DWORD app, DWORD message)
{
    return app == MESSENGER && message != 0x200023 && message != 0x20002B && message != 0x20002C;
}
static int MessengerCall(DWORD app, DWORD message, void* data, void* more)      // 500
{
    return MsgOurs(app, message) ? MessengerAnswer(message, (DWORD*)data) : XAM_CALL(app, message, data, more);
}
// 503 for app 247: put  "if (MsgOurs(app, message)) return MessengerStart(message, overlapped, data);"  first in StartRequest.
// 9199 runs it on a task and completes it with the answer (91727B68 -> 501). Here it is complete on return.
static int MessengerStart(DWORD message, DWORD* overlapped, void* data)
{
    int r = MessengerAnswer(message, (DWORD*)data);
    if (!overlapped) {                      // waited for; the pages read the answer with RtlGetLastError (901139A0)
        ((void (*)(DWORD))0x81721A70)(r);   // 1007
        return 0;
    }
    overlapped[1] = 0;
    overlapped[2] = 0;
    overlapped[6] = r;
    __lwsync();
    overlapped[0] = r < 0 ? 1627 : 0;
    if (overlapped[3]) ((int (*)(HANDLE))0x81721D08)((HANDLE)overlapped[3]);    // 1056. No page gives a completion routine
    return 0;
}
