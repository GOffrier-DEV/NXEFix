# AvatarMiniCreator.xex
9199: 1700 (81916F90) -> 21018h, 8 bytes {user, flags} -> "avatarminicreator.xex". 17559: 1700 (816C45F8) -> same message and bytes -> "Guide.AvatarMiniCreator.xex".
No translation; flag 1: go on to create profile (719, 6) afterwards. No overlapped, no result. All CONFIRMED.
Image 496 KB, 72 xam calls, none missing, argument registers equal. Image 90100000. GetCurSel patched, AsyncTaskManager is its own.
Saving: XamAvatarSetManifest (1508), message 600009h, 1004 bytes in both. Then, only when signed in to LIVE, it sends avatar-body.png to the server
(operation E13h, same in both schemas): without a server the "updating" scene ends with the request's error; the avatar is saved before that.
Not checked: that all 12 built-in avatars' parts (avatar_metadata00..11.bin, 1000 bytes) are in 17559's avatar files.
9199's AvatarEditor.xex (SystemUpdate_9199, FFFE07DF00000003; title 584D07D1, 54 MB in memory) isn't used. All xam calls exist in 17559 and it would most likely start, but it asks for version 2 of
the avatar service (920D8410); below 3 xam 17559 (8196B728) gives out the old set of clothes, AvatarAssetPackLegacyV1.toc, and refuses items of the new kind (81965B98). It writes the whole avatar back
(1508 at 9206DCF8, 1000 bytes). What becomes of newer items an avatar wears isn't known: only a profile made for the test can tell.
"More" starts AvatarEditor.xex: kEditor in pages\host.inl. skin.xex has to be built with this page (List_AvatarFullBody).
