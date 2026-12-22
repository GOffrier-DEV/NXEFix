// gamerprofile.xex 9199 on xam 17559. Included by guide_pages.inl (needs Shim, COUNT, Connect, Main, FOLDER, No of guide.cpp).
// 0 to 7 are the same pages with the same 0x220 bytes. 8 and 9 are 17559's Kinect lists: 9199 has none, reads past its table
static const DWORD* OpenProfile(const DWORD* p, DWORD*) { return p && p[1] > 7 ? No : p; }

// ---- the avatar editor and the camera ----
// 9199 looks the program up in its packages and starts it from there; 17559 has a call for it
static int FindProgram(const char* name, char* path, DWORD room, DWORD* flags)
{
    int (*find)(const char*, char*, DWORD, DWORD*) = (int (*)(const char*, char*, DWORD, DWORD*))0x816E8D40;
    if (!strcmp(name, "AvatarEditor.xex")) { if (room) path[0] = 0; return 0; }
    return find(!strcmp(name, "voicemail.xex") ? "Guide.Voicemail.xex" : name, path, room, flags);     // it takes the pictures
}
static int LaunchProgram(const char*, const char*)          // only the avatar editor
{
    const DWORD* app = *(const DWORD**)0x90123C54;
    return ((int (*)(DWORD, DWORD, const WCHAR*))0x816E2ED0)(app[0x48 / 4], 0, NULL);
}

// ---- reputation ----
// 17559 opens player feedback only while connected, 9199 always (xam 9199 81917588). The same for 710 (0) and 723 (1), with a XUID
static int ShowFeedback(DWORD user, ULONGLONG xuid, DWORD what)
{
    if (user >= 4 && user != 0xFD) return 87;
    struct { DWORD user, zero; ULONGLONG xuid; DWORD what, zero2; } p = { user, 0, xuid, what, 0 };
    DWORD how = ((int (*)(DWORD))0x816DAD00)(user) ? 3 : 2;                                             // a guest
    if (!((int (*)(DWORD))0x816DAA60)(user)) how = 0;                                                   // not an online profile
    if (!((int (*)(DWORD))0x816CAC60)(how)) return 5;
    int r = ((int (*)(DWORD, DWORD, void*, DWORD))0x816A2FF8)(0xFE, 0x21009, &p, sizeof(p));
    return ((int (*)(int, int))0x816C16C8)(r, 0);
}
static int ShowReputation(DWORD user) { return ShowFeedback(user, 0, 2); }

static const Shim kGamerprofile[] = {
    { 599, (void*)LaunchProgram }, { 724, (void*)ShowReputation }, { 1600, (void*)FindProgram }, KEYBOARD,
};
