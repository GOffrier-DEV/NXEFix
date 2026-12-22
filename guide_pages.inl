// Which 9199 page stands for which of 17559's. Included by guide.cpp.
// open(): p = the parameters 17559's xam made for its page (NULL: none). Returns what 9199's page expects, in p itself or in
// room (ROOM words, zero), or No if 9199's page can't do it: then 17559's opens. It is asked twice, so it may not change p.
// The numbers are from xam 17559 816C77C8 (one case per page) and xam 9199 81919420.

#include "pages/keys.inl"
#include "pages/friends.inl"
#include "pages/gamerprofile.inl"
#include "pages/quickchat.inl"
#include "pages/voicemail.inl"

static const DWORD* Same(const DWORD* p, DWORD*) { return p; }
static const DWORD* Next(const DWORD* p, DWORD*) { return p ? p + 1 : p; }      // 17559 has a word more in front

// hud.xex: {?, user, page, ..}. The pages kept their numbers: 0 Guide, 1 message box, 2 .., all with the word in front
#define HUD_PAGES (1 << 0)
static const DWORD* OpenHud(const DWORD* p, DWORD*)
{
    if (!p) return p;                       // the Guide button
    return p[2] < 32 && (HUD_PAGES >> p[2] & 1) ? p + 1 : No;
}
static const DWORD* OpenFeedback(const DWORD* p, DWORD*) { return p && p[4] > 2 ? No : p; }     // its table has three scenes
// 627 starts everything that isn't a disc: the three Quick Launch lists (913F8224) and the Games tab (913F9D40).
// item: XCONTENT_DATA of 512 bytes, file name at +264. The Guide closes itself when 0 comes back.
static int LaunchContent(BYTE* item, const char* file)
{
    if (!memcmp(item + 264, "PRISM_", 6)) return PackageLaunch((const char*)item + 264) ? 0 : 2;       // 2: its own error message
    return ((int (*)(BYTE*, const char*))0x816F00C8)(item, file);
}
static const Shim kHud[] = { { 627, (void*)LaunchContent } };

static const DWORD* OpenKeyboard(const DWORD* p, DWORD* r)
{
    // {user, r9, flags, default text, title, description, result, room.., overlapped}; 9199 has a branding pointer behind the flags
    if (!p || (p[2] & 0x08000000)) return No;               // XamShowBrandedKeyboardUI: a handle there, a pointer here
    r[0] = p[0]; r[1] = p[1]; r[2] = p[2]; r[3] = 0;
    memcpy(r + 4, p + 3, 5 * 4);
    return r;
}
static const DWORD* OpenDevices(const DWORD* p, DWORD* r)
{
    // {?, user, content type, flags, bytes (8), result, overlapped, ?} -> {user, content type, flags, 0, bytes (8), result, overlapped}
    if (!p) return No;
    r[0] = p[1]; r[1] = p[2]; r[2] = p[3];
    memcpy(r + 4, p + 4, 4 * 4);
    return r;
}
static const DWORD* OpenCreate(const DWORD* p, DWORD* r)    // {user, what, ..} of 0x88 bytes -> 0x10 bytes; 9199's sign in gives none
{
    if (!p) return p;
    if (p[1] > 3) return No;                // 11, 13 and 14 are new in 17559 (816C34D8, 816C3750)
    r[0] = p[0]; r[1] = p[1];
    return r;
}

// A page's own shims.cpp goes in here: #include it, and SHIMS(kNAME) in its line instead of NONE.
// A page with a call that is neither in 17559 nor in a table is not used (0xE9000001 says which).
// marketplace.xex: 17559 has Guide.MP.*.xex (81A825B8) with other parameters. party.xex and xmsgr.xex are resident programs, not pages.
static const Page kPages[] = {
    { "hud.xex", "guide", OpenHud, SHIMS(kHud) },
    { "Guide.Friends.xex", "friends", OpenFriends, SHIMS(kFriends) },                     // 0x650 bytes in both
    { "Guide.ChatAndMessenger.xex", "quickchat", OpenQuickchat, SHIMS(kQuickchat) },
    { "Guide.Voicemail.xex", "voicemail", Same, SHIMS(kVoicemail) },                 // 0x34 bytes in both
    { "Guide.PlayerFeedback.xex", "feedback", OpenFeedback, NONE },             // 0x18 bytes in both
    { "gamerprofile.xex", "gamerprofile", OpenProfile, SHIMS(kGamerprofile) },                 // 0x220 bytes in both
    { "signin.xex", "signin", Next, NONE },                             // {?, user, panes, flags, overlapped}
    { "createprofile.xex", "createprofile", OpenCreate, NONE },
    { "deviceselector.xex", "deviceselector", OpenDevices, NONE },
    { "vk.xex", "vk", OpenKeyboard, NONE },
    { "minimediaplayer.xex", "minimediaplayer", Same, NONE },           // no parameters
    { "Guide.AvatarMiniCreator.xex", "avatarminicreator", Same, NONE }, // 8 bytes in both
};
