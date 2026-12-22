// vk.xex: how it is opened. It needs no changed calls beyond guide.cpp's table.
// 74 imports, 70 of them are in 17559's own vk.xex with the same arguments.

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
