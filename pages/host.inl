// ---- shared by several pages ----
// 17559 answers XM_GET_CURSEL (2007) and XM_GET_ITEMCONTROL (2009) with 28 bytes, 9199's pages have room for 8 (the message is
// right behind it on their stack). The first two words are the same: item, sub item / control.
struct PageMessage { DWORD size, id; BOOL handled; DWORD dataSize; DWORD* data; };
static int SendMessage28(HANDLE object, PageMessage* m)
{
    int (*send)(HANDLE, PageMessage*) = (int (*)(HANDLE, PageMessage*))0x817B3D10;
    if ((m->id != 2007 && m->id != 2009) || m->dataSize != 8) return send(object, m);
    DWORD room[7] = { m->data[0], m->data[1] };
    DWORD* data = m->data;
    m->data = room;
    m->dataSize = sizeof(room);
    int r = send(object, m);
    data[0] = room[0];
    data[1] = room[1];
    m->data = data;
    m->dataSize = 8;
    return r;
}
// The avatar programs are not packages with these names any more. createprofile and signin of 17559 ask for the size of
// Guide.AvatarMiniCreator.xex and call XamLaunchAvatarEditor. The launch data is the same: 'EPIX', user, 0, page (128 letters,
// "Marketplace" from the Guide's Avatar Marketplace, else none).
static struct { DWORD user, flags; WCHAR page[129]; } g_editor;
static int FindPackage(const char* name, char* path, DWORD room, BOOL* found)
{
    if (!_stricmp(name, "avatarminicreator.xex"))
        return ((DWORD (*)(const char*))0x816EA4A0)("Guide.AvatarMiniCreator.xex") ? 0 : (int)0x80070002;
    if (!_stricmp(name, "AvatarEditor.xex")) { if (path && room) path[0] = 0; return 0; }       // LaunchImage does it
    return ((int (*)(const char*, char*, DWORD, BOOL*))0x816E8D40)(name, path, room, found);
}
static int SetLaunchData(const DWORD* data, DWORD size)
{
    if (size == 268 && data[0] == 0x45504958) { memcpy(&g_editor, data + 1, 264); return 0; }     // XamLaunchAvatarEditor makes its own
    return ((int (*)(const void*, DWORD))0x8169F4A8)(data, size);
}
static int LaunchImage(const char* path, const char* name)
{
    if (!_stricmp(name, "AvatarEditor.xex")) return ((int (*)(DWORD, DWORD, const WCHAR*))0x816E2ED0)(g_editor.user, g_editor.flags, g_editor.page[0] ? g_editor.page : NULL);
    return ((int (*)(const char*, const char*))0x816F0108)(path, name);
}
#define EDITOR { 422, (void*)SetLaunchData }, { 599, (void*)LaunchImage }, { 1600, (void*)FindPackage }
static const Shim kEditor[] = { EDITOR };                  // avatarminicreator.xex needs nothing else
