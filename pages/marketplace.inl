// marketplace.xex 9199 on xam 17559: the download list, the details of one download, redeeming a code. patches\Marketplace.md has the whole
// table. Everything that buys or signs up stays with 17559's programs: some of those requests got more arguments since.

// 17559: {216, FFFF0001, ?, user, xuid (8), type, ?, offer (8), categories, content types, silent, ?, .., +50h overlapped, +54h Kinect}
// (816C6168, 816C4BE0). 9199: {user, ?, xuid (8), type, ..} up to +48h overlapped: 8 less from the xuid on (81917658)
static const DWORD* OpenMarketplace(const DWORD* p, DWORD* r)
{
    if (!p || p[0] != 216 || p[21] || (p[6] != 12 && p[6] != 13 && p[6] != 7)) return No;       // 12: active downloads, 13: one of them, 7: a code
    if (p[6] == 7 && ((int (*)(DWORD))0x816DD118)(p[3]) != 2) return No;        // 528. Not connected: 9199's goes to the page that sells memberships (9010CC74)
    r[0] = p[3];
    memcpy(r + 2, p + 4, 17 * 4);
    return r;
}

// "Change storage device" in the details: the page loads deviceselector.xex itself, the same way as the keyboard (keys.inl), and
// that is 17559's. Its scene (916D6CB8) takes a word more in front, 40 bytes
static HANDLE g_selector;
static int (*g_selectorCreate)(const DWORD* p, HANDLE* scene);
static int SelectorCreate(const DWORD* p, HANDLE* scene)    // {user, content type, flags, 0, bytes (8), result, overlapped}
{
    __declspec(align(8)) static DWORD q[10];
    memset(q, 0, sizeof(q));
    q[1] = p[0];
    q[2] = p[1];
    q[3] = p[2] | 0x40000;                                  // without the cloud, 9199 has none
    memcpy(q + 4, p + 4, 4 * 4);
    return g_selectorCreate(q, scene);
}
static LONG MarketLoadProgram(const char* name, DWORD flags, DWORD version, HANDLE* module)
{
    LONG r = LoadProgram(name, flags, version, module);
    if (r < 0) return r;
    if (!strcmp(name, "deviceselector.xex")) g_selector = *module;
    else if (g_selector == *module) g_selector = NULL;      // that one is gone and its handle is used again
    return r;
}
static LONG MarketProgramCall(HANDLE module, DWORD ordinal, void** to)
{
    LONG r = GetProgramCall(module, ordinal, to);
    if (r >= 0 && ordinal == 3 && module && module == g_selector) {
        g_selectorCreate = (int (*)(const DWORD*, HANDLE*))*to;
        *to = (void*)SelectorCreate;
    }
    return r;
}

static const Shim kMarketplace[] = {
    { 572, (void*)SaveLiveId },                             // friends.inl. Only on the way to a purchase (the password page), not reached
    { KERNEL(407), (void*)MarketProgramCall }, { KERNEL(409), (void*)MarketLoadProgram }, { KERNEL(417), (void*)UnloadProgram },
};
