// Which 9199 page stands for which of 17559's. Included by guide.cpp.
// open(): p = the parameters 17559's xam made for its page (NULL: none). Returns what 9199's page expects, in p itself or in
// room (ROOM words, zero), or No if 9199's page can't do it: then 17559's opens. It is asked twice, so it may not change p.
// The numbers are from xam 17559 816C77C8 (one case per page) and xam 9199 81919420.

#include "pages/vk.inl"
#include "pages/keys.inl"
#include "pages/friends.inl"
#include "pages/gamerprofile.inl"
#include "pages/quickchat.inl"
#include "pages/voicemail.inl"
#include "pages/marketplace.inl"
#include "pages/signin.inl"
#include "pages/createprofile.inl"
#include "pages/deviceselector.inl"

static const DWORD* Same(const DWORD* p, DWORD*) { return p; }

// hud.xex: {?, user, page, ..}: 0 the Guide, 1 message box, 2 Live upsell, 3 voice, 4 family timer, 5 Quick Launch are the same in
// both. 7 is 9199's store picker, only our ShowStore asks for it. 17559's 6 (Preferences) and 8 (SmartGlass) are others in 9199
static const DWORD* OpenHud(const DWORD* p, DWORD*)
{
    if (!p) return p;                       // the Guide button
    if (p[0] == 0x4E584538) return p[2] == 8 ? p + 1 : No;     // ours, from the dash: 9199's first run welcome
    if (p[2] > 5 && p[2] != 7) return No;
    if (p[2] == 1) {                        // {?, user, 1, title, text, buttons, .., +470 flags, +474 result, +478 overlapped}
        DWORD flags = p[0x470 / 4], kind = flags & 0xF0000;
        if ((flags & 0x2000) || kind == 0x60000 || kind == 0x70000) return No;      // Kinect's boxes: visuals 9199 has not
    }
    return p + 1;
}
static const DWORD* OpenFeedback(const DWORD* p, DWORD*) { return p && p[4] > 2 ? No : p; }     // its table has three scenes
// 627 starts everything that isn't a disc: the three Quick Launch lists (913F8224) and the Games tab (913F9D40).
// item: XCONTENT_DATA of 512 bytes, file name at +264. The Guide closes itself when 0 comes back.
static int LaunchContent(BYTE* item, const char* file)
{
    if (!memcmp(item + 264, "PRISM_", 6)) return PackageLaunch((const char*)item + 264) ? 0 : 2;       // 2: its own error message
    return ((int (*)(BYTE*, const char*))0x816F00C8)(item, file);
}
static const Shim kHud[] = { { 627, (void*)LaunchContent }, EDITOR };

// A page's own shims.cpp goes in here: #include it, and SHIMS(kNAME) in its line instead of NONE.
// A page with a call that is neither in 17559 nor in a table is not used (0xE9000001 says which).
// marketplace.xex: 17559 has Guide.MP.*.xex (81A825B8) with other parameters, one of them is replaced. party.xex and xmsgr.xex are resident programs, not pages.
static const Page kPages[] = {
    { "hud.xex", "guide", OpenHud, SHIMS(kHud) },
    { "Guide.Friends.xex", "friends", OpenFriends, SHIMS(kFriends) },                     // 0x650 bytes in both
    { "Guide.ChatAndMessenger.xex", "quickchat", OpenQuickchat, SHIMS(kQuickchat) },
    { "Guide.Voicemail.xex", "voicemail", Same, SHIMS(kVoicemail) },                 // 0x34 bytes in both
    { "Guide.PlayerFeedback.xex", "feedback", OpenFeedback, NONE },             // 0x18 bytes in both
    { "gamerprofile.xex", "gamerprofile", OpenProfile, SHIMS(kGamerprofile) },                 // 0x220 bytes in both
    { "signin.xex", "signin", OpenSignin, SHIMS(kSignin) },
    { "createprofile.xex", "createprofile", OpenCreateProfile, SHIMS(kCreateProfile) },
    { "deviceselector.xex", "deviceselector", OpenDeviceSelector, SHIMS(kDeviceSelector) },
    { "vk.xex", "vk", OpenKeyboard, SHIMS(kVk) },
    { "minimediaplayer.xex", "minimediaplayer", Same, NONE },           // no parameters
    { "Guide.AvatarMiniCreator.xex", "avatarminicreator", Same, SHIMS(kEditor) }, // 8 bytes in both
    { "Guide.MP.Download.xex", "marketplace", OpenMarketplace, SHIMS(kMarketplace) },
};
