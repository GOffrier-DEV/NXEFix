#define KERNEL(ordinal) (WORD)(0x8000 | (ordinal))         // a kernel call in a page's own table
// ---- the keyboard inside a page ----
// The page loads vk.xex itself (kernel 409), takes four functions from it (407) and puts its scene over its own: 1 register,
// 2 unregister, 3 make the scene, 4 was it accepted. 17559's has no branding pointer in the parameters.
// The same code is in friends, marketplace and createprofile.
static HANDLE g_keys;                       // loaded now
static bool g_keysOurs;
static int (*g_keysCreate)(const DWORD* p, HANDLE* scene);

static int NotAnApp(HANDLE, DWORD, void*, DWORD) { return 0; }                  // the page is the application
static const Shim kKeys[] = {
    { 587, (void*)NotAnApp }, { 588, (void*)NotAnApp },
#ifdef VK_SHIMS
    VK_SHIMS                                // what vk.xex needs changed on its own
#endif
};
static LONG LoadProgram(const char* name, DWORD flags, DWORD version, HANDLE* module)
{
    if (strcmp(name, "vk.xex")) return XexLoadImage(name, flags, version, module);
    HANDLE m = NULL;
    if (XexLoadImage(FOLDER "vk.xex", 8, 0, &m) >= 0) {
        if (!Connect(m, kKeys, COUNT(kKeys), true) && Main(m, 1)) {
            g_keys = *module = m;
            g_keysOurs = true;
            return 0;
        }
        XexUnloadImage(m);
    }
    LONG r = XexLoadImage(name, flags, version, module);
    g_keys = r >= 0 ? *module : NULL;
    g_keysOurs = false;
    return r;
}
static int KeysCreate(const DWORD* p, HANDLE* scene)        // {user, room, flags, branding, text, title, description, result, overlapped}
{
    static DWORD q[8];                      // 17559's: without the branding. One keyboard at a time
    memcpy(q, p, 3 * 4);
    memcpy(q + 3, p + 4, 5 * 4);
    return g_keysCreate(q, scene);
}
static LONG GetProgramCall(HANDLE module, DWORD ordinal, void** to)
{
    static void* const ours[4] = { (void*)0x917D86C8, (void*)0x917D83E8, (void*)0x917D8378, (void*)0x917D8390 };    // vk.xex 9199
    if (!module || module != g_keys) return XexGetProcedureAddress(module, ordinal, to);
    if (g_keysOurs) {
        if (ordinal - 1 > 3) return (LONG)0xC0000138;
        *to = ours[ordinal - 1];
        return 0;
    }
    LONG r = XexGetProcedureAddress(module, ordinal, to);
    if (r >= 0 && ordinal == 3) {
        g_keysCreate = (int (*)(const DWORD*, HANDLE*))*to;
        *to = (void*)KeysCreate;
    }
    return r;
}
static LONG UnloadProgram(HANDLE module)
{
    if (module && module == g_keys) {
        if (g_keysOurs) Main(module, 0);
        g_keys = NULL;
        g_keysOurs = false;
    }
    return XexUnloadImage(module);
}

#define KEYBOARD { KERNEL(407), (void*)GetProgramCall }, { KERNEL(409), (void*)LoadProgram }, { KERNEL(417), (void*)UnloadProgram }
