// Quickchat.xex 9199 on xam 17559: what it needs beyond guide.cpp's table. The Messenger service (app F7) is
// answered by ..\messenger.inl for all pages.

// 445 (8193A658): the messenger light of the text pad. Its first half is for r5 = 0 only, the page always passes 1
static DWORD TextPadLight(DWORD user, DWORD state, BOOL)
{
    static void* set;
    HANDLE kernel = NULL;
    if (!set && (XexGetModuleHandle("xboxkrnl.exe", &kernel) < 0 || XexGetProcedureAddress(kernel, 688, &set) < 0)) set = NULL;
    return set ? ((DWORD (*)(DWORD, DWORD))set)(user, state) : 0;      // XInputdSetTextMessengerIndicator
}

// 574, 575 (8192A450, 8192A530; 537 and 538 kept their arguments): profile setting 1004003D, "is the Windows Live ID password saved"
#define DASHBOARD 0xFFFE07D1
#define SETTING   0x1004003D
static int GetPasswordSaved(DWORD user, DWORD* value)
{
    __declspec(align(8)) DWORD result[12];          // {count, settings, one setting of 40 bytes}
    DWORD id = SETTING, size = sizeof(result);
    result[0] = 0;
    int r = ((int (*)(DWORD, DWORD, DWORD, const void*, DWORD, const DWORD*, DWORD*, void*, void*))0x816B1F28)
        (DASHBOARD, user, 0, NULL, 1, &id, &size, result, NULL);
    if (r) return r > 0 ? (r & 0xFFFF) | 0x80070000 : r;
    if (result[0] != 1 || result[6] != SETTING || result[2] == 0 || result[2] == 3 || *(BYTE*)&result[8] != 1) return (int)0x80004005;
    *value = result[10];
    return 0;
}
static int SetPasswordSaved(DWORD user, DWORD value)
{
    __declspec(align(8)) DWORD setting[10] = { 0 };
    setting[2] = user;
    setting[4] = SETTING;
    *(BYTE*)&setting[6] = 1;
    setting[8] = value;
    int r = ((int (*)(DWORD, DWORD, DWORD, const void*, void*))0x816B1968)(DASHBOARD, user, 1, setting, NULL);
    return r > 0 ? (r & 0xFFFF) | 0x80070000 : r;
}

// 572 has other arguments now (user, on or off, overlapped): 9199's password would be taken for the overlapped.
// Windows Live IDs can't be stored this way any more.
static int SaveCredentials(DWORD, const WCHAR*, const WCHAR*, void*) { return (int)0x80004005; }

// 767 (81915328): the keyboard for a message in a conversation. The conversation is gone from 17559's parameters
static DWORD ShowConversationKeyboard(DWORD user, DWORD flags, DWORD, const WCHAR* text, const WCHAR* title, const WCHAR* description,
    WCHAR* result, DWORD room, void* overlapped)
{
    return ((DWORD (*)(DWORD, DWORD, const WCHAR*, const WCHAR*, const WCHAR*, WCHAR*, DWORD, void*))0x816C1F38)
        (user, flags, text, title, description, result, room, overlapped);
}

static const Shim kQuickchat[] = {
    { 445, (void*)TextPadLight }, { 572, (void*)SaveCredentials }, { 574, (void*)GetPasswordSaved }, { 575, (void*)SetPasswordSaved },
    { 767, (void*)ShowConversationKeyboard },
};

// ---- how it is opened ----
// 17559 passes {user, flags}, 9199 expects {user, flags, conversation}. Flags: 17559's 1 and 2 (XamShowGameVoiceChannelUI)
// are 9199's 2 and 4; 9199's 1 is "open this conversation" and 17559 has none, so 4 carries it from ShowMessenger to here.
static DWORD g_conversation;
static void QuickchatParameters(const DWORD* from, DWORD to[3])
{
    DWORD f = from[1];
    to[0] = from[0];
    to[1] = (f & 3) ? (f & 3) << 1 : (f & 4) >> 2;
    to[2] = (f & 4) ? g_conversation : 0;
}
// 766 for the pages and the Guide in place of guide.cpp's, once this page answers: opens on the Messenger tab
static DWORD ShowMessenger9199(DWORD user, DWORD conversation)
{
    g_conversation = conversation;
    return ((DWORD (*)(DWORD, DWORD))0x816C2060)(user, 4);              // 2871 XamShowQuickChatUIp
}
static const DWORD* OpenQuickchat(const DWORD* p, DWORD* r)
{
    if (!p) return No;
    QuickchatParameters(p, r);
    return r;
}
