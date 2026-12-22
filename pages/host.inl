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
// 978 (8193B138): 9199 has the languages 1 to 12, anything else is English there. 17559 has 13 to 16 too, and Simplified Chinese is 17, not 10
static DWORD OldLanguage()
{
    DWORD language = Language();
    return language == 17 ? 10 : !language || language > 12 ? 1 : language;
}
// 974 (8193B1E0): was a function without arguments that returns a name; 17559's prints one to (room, buffer) and returns 0. Called the old way
// it writes to whatever is in r4, and the caller gets NULL for the name. Friends (a message with a text of the server's) and the dash
const char* OldLocale()
{
    static const char names[12][8] = { "en-US", "ja-JP", "de-DE", "fr-FR", "es-ES", "it-IT", "ko-KR", "zh-TW", "pt-PT", "zh-CHS", "pl-PL", "ru-RU" };
    return names[OldLanguage() - 1];
}
// 550, 574, 575 of 9199 (8192A450, 8192A530; 537 and 538 kept their arguments): a DWORD setting of a profile
static int GetSetting(DWORD user, DWORD id, DWORD* value)
{
    __declspec(align(8)) DWORD result[12];          // {count, settings, one setting of 40 bytes}
    DWORD size = sizeof(result);
    result[0] = 0;
    int r = ((int (*)(DWORD, DWORD, DWORD, const void*, DWORD, const DWORD*, DWORD*, void*, void*))0x816B1F28)
        (0xFFFE07D1, user, 0, NULL, 1, &id, &size, result, NULL);
    if (r) return r > 0 ? (r & 0xFFFF) | 0x80070000 : r;
    if (result[0] != 1 || result[6] != id || result[2] == 0 || result[2] == 3 || *(BYTE*)&result[8] != 1) return (int)0x80004005;
    *value = result[10];
    return 0;
}
static int SetSetting(DWORD user, DWORD id, DWORD value)
{
    __declspec(align(8)) DWORD setting[10] = { 0 };
    setting[2] = user;
    setting[4] = id;
    *(BYTE*)&setting[6] = 1;                        // XUSER_DATA_TYPE_INT32
    setting[8] = value;
    int r = ((int (*)(DWORD, DWORD, DWORD, const void*, void*))0x816B1968)(0xFFFE07D1, user, 1, setting, NULL);
    return r > 0 ? (r & 0xFFFF) | 0x80070000 : r;
}
// 574, 575: "is the Windows Live ID password saved"
static int GetPasswordSaved(DWORD user, DWORD* value) { return GetSetting(user, 0x1004003D, value); }
static int SetPasswordSaved(DWORD user, DWORD value) { return SetSetting(user, 0x1004003D, value); }
// The avatar programs are not packages with these names any more. createprofile and signin of 17559 ask for the size of
// Guide.AvatarMiniCreator.xex and call XamLaunchAvatarEditor. The launch data is the same: 'EPIX', user, 0, page (128 letters,
// "Marketplace" from the Guide's Avatar Marketplace, else none).
static struct { DWORD user, flags; WCHAR page[129]; } g_editor;
static int FindPackage(const char* name, char* path, DWORD room, BOOL* found)
{
    if (!_stricmp(name, "avatarminicreator.xex"))
        return ((DWORD (*)(const char*))0x816EA4A0)("Guide.AvatarMiniCreator.xex") ? 0 : (int)0x80070002;
    if (!_stricmp(name, "AvatarEditor.xex")) { if (path && room) path[0] = 0; return 0; }       // LaunchImage does it
    if (!strcmp(name, "voicemail.xex")) name = "Guide.Voicemail.xex";       // gamerprofile: it takes the pictures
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
