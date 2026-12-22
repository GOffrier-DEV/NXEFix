// Friends.xex 9199 on xam 17559: only what differs beyond guide.cpp's table (842 587 588 798 834 487 488 503 550 766 1400 1403).
// Entries here go before the common ones: 550, 1400 and 1403 are more exact than the Guide's.
// ---- party: xam only passes these on to application 244. 9199 had it in every console (party.xex), 17559 has it in Xam.Community.xex,
// which is allowed to be missing. Then nothing is written and the page would read its own stack. ----
static int PartyList(DWORD active, DWORD* list)             // 2815: {count, -, 32 x 120}
{
    list[0] = 0;
    return ((int (*)(DWORD, DWORD*))0x816AFB78)(active, list);
}
static int PartyListInternal(DWORD* list)                   // 2823: {count, -, 32 x 128}, the same in 17559 (819041C8)
{
    list[0] = 0;
    return ((int (*)(DWORD*))0x816AFBB8)(list);
}
static int PartyState(DWORD* state, DWORD* reason)          // 2831: 0 none, 1 and 3 on the way, 2 in a party. The page passes NULL for the second
{
    DWORD unused;
    if (!reason) reason = &unused;
    *state = 0;
    *reason = 0;
    return ((int (*)(DWORD*, DWORD*))0x816AFDE8)(state, reason);
}
static int PartyAccess(DWORD user, DWORD* level)            // 2840: 0 is allowed
{
    *level = 1;
    return ((int (*)(DWORD, DWORD*))0x816B0020)(user, level);
}
static int PartyJoinable(DWORD* joinable)                   // 2825
{
    *joinable = 0;
    return ((int (*)(DWORD*))0x816AFC70)(joinable);
}
static int PartyInvite(DWORD user, const ULONGLONG* xuids, DWORD count, const WCHAR* text)      // 2814: 17559 does nothing for more than one
{
    if (count > 100) return 87;
    int result = 0;
    for (DWORD i = 0; i < count; i++) {
        int r = ((int (*)(DWORD, ULONGLONG, const WCHAR*))0x816AFB18)(user, xuids[i], text);
        if (r && !result) result = r;
    }
    return result;
}

// ---- calls that are gone ----
static int NoTitleKey(ULONGLONG*, BYTE*) { return 0; }      // 467: a session's id and key; the page makes random ones unless this is 4 (9010D850)

static bool Setting(DWORD user, DWORD id, DWORD* value)     // as 9199's xam did it for 550 and 574: a DWORD setting of the profile
{
    DWORD buffer[12], size = sizeof(buffer);
    memset(buffer, 0, sizeof(buffer));
    int r = ((int (*)(DWORD, DWORD, DWORD, const ULONGLONG*, DWORD, const DWORD*, DWORD*, void*, void*))0x816B1F28)
        (0xFFFE07D1, user, 0, NULL, 1, &id, &size, buffer, NULL);
    if (r || buffer[0] != 1 || buffer[6] != id || buffer[2] == 0 || buffer[2] == 3 || *(BYTE*)&buffer[8] != 1) return false;
    *value = buffer[10];
    return true;
}
static struct { ULONGLONG xuid; bool known, on; } g_messenger[4];       // xam kept it with the user
static bool Messenger(DWORD user, bool** known, bool** on)
{
    ULONGLONG xuid = 0;
    if (user > 3 || ((int (*)(DWORD, DWORD, ULONGLONG*))0x816D8590)(user, 1, &xuid) < 0) return false;
    if (g_messenger[user].xuid != xuid) { g_messenger[user].xuid = xuid; g_messenger[user].known = false; }
    *known = &g_messenger[user].known;
    *on = &g_messenger[user].on;
    return true;
}
static int GetMessengerSignIn(DWORD user)                   // 550, setting 1004003E
{
    bool *known, *on;
    if (!Messenger(user, &known, &on)) return 0;
    if (!*known) {
        DWORD value = 0;
        *on = Setting(user, 0x1004003E, &value) && (value & 1);
        *known = true;
    }
    return *on;
}
static int SetMessengerSignIn(DWORD user, DWORD value)      // 549
{
    bool *known, *on;
    if (!Messenger(user, &known, &on)) return 0;
    if (*known && *on == (value != 0)) return 0;
    DWORD setting[10];
    memset(setting, 0, sizeof(setting));
    setting[2] = user;
    setting[4] = 0x1004003E;
    *(BYTE*)&setting[6] = 1;                                // XUSER_DATA_TYPE_INT32
    setting[8] = value;
    ((int (*)(DWORD, DWORD, DWORD, const void*, void*))0x816B1968)(0xFFFE07D1, user, 1, setting, NULL);
    *known = true;
    *on = (value & 1) != 0;
    return 0;
}
static int GetMessengerSignUp(DWORD user, DWORD* value)     // 574, setting 1004003D
{
    return Setting(user, 0x1004003D, value) ? 0 : (int)0x80004005;
}
static int GetReminders(DWORD, void*, DWORD* count) { if (count) *count = 0; return 1168; }     // 1400: xam's reminder manager is gone
static int NoReminder(DWORD, const void*) { return 1168; }                                      // 1402 set, 1403 delete

// ---- calls that changed ----
static int JoinById(DWORD user, ULONGLONG xuid, DWORD title, ULONGLONG session)     // 787: 17559 has one more
{
    return ((int (*)(DWORD, ULONGLONG, DWORD, ULONGLONG, DWORD))0x816C22C0)(user, xuid, title, session, 0);
}
// 572 was (user, mail, password, overlapped) and is (user, flag, overlapped): the password would be taken for the overlapped
static int SaveLiveId(DWORD, const WCHAR*, const WCHAR*, void*) { return (int)0x80004005; }
static int VisualCreate(const WCHAR* name, const WCHAR* prefix, HANDLE* visual)     // 930: made by name, no scene is asked: 9199's skin has the prefix
{
    return ((int (*)(const WCHAR*, const WCHAR*, HANDLE*))0x817C4D88)(name, prefix ? prefix : L"nxe_", visual);
}

static const Shim kFriends[] = {
    { 467, (void*)NoTitleKey }, { 549, (void*)SetMessengerSignIn }, { 550, (void*)GetMessengerSignIn }, { 572, (void*)SaveLiveId },
    { 574, (void*)GetMessengerSignUp }, { 787, (void*)JoinById }, { 930, (void*)VisualCreate },
    { 1400, (void*)GetReminders }, { 1402, (void*)NoReminder }, { 1403, (void*)NoReminder },
    { 2814, (void*)PartyInvite }, { 2815, (void*)PartyList }, { 2823, (void*)PartyListInternal }, { 2825, (void*)PartyJoinable },
    { 2831, (void*)PartyState }, { 2840, (void*)PartyAccess },
    KEYBOARD,
};

// ---- the block the page is opened with: xam 17559's into 9199's, both 1616 bytes. For 80000004 with bit 0 of a[0] set only:
// what comes back from 80000009 already is 9199's. ----
static void FriendsOpen(const DWORD* from, DWORD* to)
{
    memcpy(to, from, 1616);
    DWORD flags = from[1];
    to[2] = from[3];                                        // +08 the overlapped (XamShowCustomMessageComposeUI, XamShowCustomPlayerListUI)
    to[3] = 0;
    if (flags & 0x80000) { to[10] = from[11]; to[11] = 0; } // XamShowJoinPartyUI: +2C, was +28
    if ((flags & 0x1000) && (to[4] | to[5])) to[0x330 / 4] = 1;     // XamShowVideoChatInviteUI: 17559 leaves the number of recipients out
    if (flags & 0x1000) to[1] &= ~0x20;                     // and marks a named recipient with 20
    if (flags & 0x100000) to[1] = (flags & ~0x100000) | 0x20;       // XamShowFofUI (friends of a friend): the profile page, which has them
}
static const DWORD* OpenFriends(const DWORD* p, DWORD* r)
{
    if (!p) return No;
    FriendsOpen(p, r);
    return r;
}
