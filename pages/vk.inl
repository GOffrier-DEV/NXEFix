// vk.xex: calls it needs changed beyond guide.cpp's table, and its line in guide_pages.inl.
// 74 imports, 70 of them are in 17559's own vk.xex with the same arguments.

// Simplified Chinese is language 17 in 17559 (xconfig.h), 10 in 9199: its scene (917D8244), its layout (917DC060)
static DWORD KeyboardLanguage()
{
    DWORD language = ((DWORD (*)())0x81699010)();
    return language == 17 ? 10 : language;
}
static const Shim kVk[] = { { 978, (void*)KeyboardLanguage } };
#define VK_SHIMS { 978, (void*)KeyboardLanguage },

// 17559: {user, length, flags, text, title, description, result, overlapped} (816C1F38, 32 bytes; branded 816C1FC0, 36)
// 9199:  {user, length, flags, conversation, text, title, description, result, overlapped} (819152A0, 36 bytes)
static const DWORD* OpenKeyboard(const DWORD* p, DWORD* r)
{
    if (!p || (p[2] & 0x08700000)) return No;       // branded; Greek, Czech/Slovak/Hungarian, Turkish: 9199 has no such layout
    if (!(p[2] & 0x07FFFFFF) && ((DWORD (*)())0x81699010)() == 14) return No;       // the console's language is Turkish
    r[0] = p[0];
    r[1] = p[1];
    r[2] = p[2] & ~0x40000000;                      // 17559's page ignores it (917D969C), here it is the Messenger window
    memcpy(r + 4, p + 3, 5 * 4);
    return r;
}
