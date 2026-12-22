// The files in HDD:\NXEfix and their languages. Included by guide.cpp.
// XUI looks for a text in the folder of the console's language first and takes the English one without a folder when there is none.
// So a file with that one folder shows the same as one with all twelve: HDD:\NXEfix\de-DE\name.xex, .., en-US without a translation. The one with
// all of them, HDD:\NXEfix\name.xex, is taken when the other isn't there. The names are xam's own (81A817C0: none for English).
static DWORD Language() { return ((DWORD (*)())0x81699010)(); }
static void FileName(char* to, const char* folder, const char* name, DWORD language)        // language 0: all of them. to: 64 characters
{
    strcpy(to, folder);
    if (language) {
        // 13 to 16 (Swedish, Turkish, Norwegian, Dutch) are new in 17559, 9199 has nothing in them
        const WCHAR* locale = language > 12 && language != 17 ? NULL : ((const WCHAR* (*)(DWORD))0x81698DC8)(language);
        if (!locale) locale = L"en-US";
        char* end = to + strlen(to);
        while (*locale) *end++ = (char)*locale++;
        *end++ = '\\';
        *end = 0;
    }
    strcat(strcat(to, name), ".xex");
}
static LONG LoadOwn(const char* name, HANDLE* module)       // on a xam task or a thread of xam's: the module is the system's
{
    char path[96];
    LONG r;
    FileName(path, FOLDER, name, Language());
    if ((r = XexLoadImage(path, 8, 0, module)) < 0) {
        FileName(path, FOLDER, name, 0);
        r = XexLoadImage(path, 8, 0, module);
    }
    // Load count: imagexex marks our files as "exports to the title" (module flags A, Microsoft's pages have 8), and the kernel never
    // lets go of those: FFFF instead of the 1 that this load would have given (XexpCompleteImageLoad, XexpReferenceModule)
    if (r >= 0 && *(WORD*)((BYTE*)*module + 0x40) == 0xFFFF) *(WORD*)((BYTE*)*module + 0x40) = 1;
    return r;
}
