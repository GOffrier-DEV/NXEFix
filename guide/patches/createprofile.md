# createprofile.xex
9199: XamShowCreateProfileUI(user, what) 81916748, XamShowLiveSignupUI 81916838 -> 2100E -> 81919420 -> XamAppLoad("createprofile.xex", p[0], p, 16). signin.xex loads it itself with p = NULL (90105F68).
17559: XamShowCreateProfileUIEx(user, what, e-mail) 816C34D8, XamShowLiveSignupUI 816C3628 -> 2100E -> 816C79B0 -> XamAppLoad(.., p[0], p, 136).
Here NO word was put in front: {user +0, what +4, e-mail +10h ..} against {user +0, what +4, 0, 0}. CONFIRMED (816C785C reads the user at +0).
-> the first two words (OpenCreateProfile); NULL stays NULL. No result (system call without overlapped).

| what | 9199 page | |
|---|---|---|
| 0, 5, 6, NULL | create, create, "Congratulations" after the avatar | 9199 |
| 1, 3 | join Live: AddXboxLive.xur, then restart into the dashboard's sign up with command 1 + parameters + xuid (90103A38) | KEEP 17559: goes to Guide.AccountRecovery.xex (90103DA0, 901042D0) |
| 2 | recover: RecoveryIntro.xur, same end | KEEP 17559 |
| 7..14 | unknown to 9199 (90106960 returns no scene) | KEEP 17559 |

1, 2 and 3 can't be 9199's: its page only introduces. Command 1 (922BDDB0, 922BE798) opens DownloadLiveSignup.xur in the dash, which fetches the sign-up program from
Xbox LIVE into the cache and starts it (922BE858, 922BE928). That program was never part of a system update, so it is in none of our files. 17559 fetches its successor the same way (XdfCacheItem).

"Join Xbox LIVE" at the end of creating: patched to XamShowLiveSignupUI(user, 0) = what 1 = 17559's page.

## Writes (each compared instruction by instruction with 17559's page, which is the same program)
- XamProfileCreate(1, &device, xuid 0, account 380, settings 2288, 0, 0, &task): 9010A248 = 9010B0B0; 8192F148 = 816DC468, 2752-byte block, same offsets. CONFIRMED
- XamProfileGetCreationStatus, XamProfileFindAccount: same. XamUserLogon flags 24h and 4A0h: same (90103810/90103980, 901038E8/90103B10). CONFIRMED
- XamWriteGamerTile, XamWriteTile, XamWriteGamerTileEx: same arguments (9010A510 = 9010B370). CONFIRMED
- ExSetXConfigSetting(3, 8), the profile signed in at power-on: 9199 stores the new xuid when there is none (90104670). 17559's page has no such call; its xam
  only reads it (81671F28) and clears it when that profile is deleted (816DC598), 8-byte xuid in both. Patched out (90104654); the format would be compatible.
- Device: enumerator (10000h, flags 0, 2 items), needs 1 MB, limits 32 profiles on type 1, 8 on 2 and 16: same (901081E8). More than one device: selector with 40200h
  (17559's flag against the cloud) in place of 200h. CONFIRMED

Keyboard inside the page: vk.xex ordinals 1..4 are the same functions; the structure lost the word at +0C (XamShowKeyboardUI 819152A0 / 816C1F38): pages/keys.inl
gives the page 9199's keyboard (its kernel calls 409/407/417) and turns the structure round when it has to fall back on 17559's. No patches for it.
