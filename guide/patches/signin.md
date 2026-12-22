# signin.xex
9199: XamShowSigninUIp(user, panes, flags) 81914D70, XamShowSigninUIEx(panes, flags, overlapped) 81914E88 -> message 21001 to app 254 -> 81919028 ->
XamAppLoad("signin.xex", user, p, 16, overlapped). Page: 901052E8.
17559: XamShowSigninUIp 816C19C8, Ex 816C1A18, XamShowNuiSigninUI 816C1968 -> 21001 -> 816C7378 -> XamAppLoad("signin.xex", p[1], p, 20, overlapped). CONFIRMED.

| 9199 | 17559 | |
|---|---|---|
| - | +00 | Kinect tracking id |
| +00 | +04 | user (255: any) |
| +04 | +08 | panes 1, 2, 4 |
| +08 | +0C | flags |
| +0C | +10 | overlapped |

-> p + 1 (OpenSignin). Result back: XamAppUnloadSelf, then XMsgCompleteIORequest(overlapped, 1627 or 0, hr, 0) in both (90104210 / 90105DC0); 995 = cancelled.

17559's page is kept for: flags & 8 (Kinect, set by 816C1968), & 4 and & 40000000 (only 17559 tests them: 90115EC0, 90106A24), any bit outside 1FFF0003,
other pane counts, data centre mode. The bits 9199 tests (1, 2, 10000..10000000) sit at the same places in 17559.

## Writes
No XamProfileCreate/Delete/Save, no content call. Only
- ExSetXConfigSettingMask(3, 12, ~4, 4) 90107FB4: the console may connect to Xbox LIVE again. Only when it was forbidden and the player chose the first
  button of the box that asks (90108088; the second one has the focus). 17559's createprofile makes the same call (901044FC). CONFIRMED
- XamUserLogonEx(4 x {xuid +0, account 380 bytes +8, device +184h}, flags, overlapped) 90107F44. 17559 8199E3E0 copies xuid, 380 bytes and +184h from
  the same places, stride 392; 17559's page builds the same array (90117640). CONFIRMED
- flags: 9199 420h, |4 unless four panes, |80h for flag 200000h. 17559's page 120420h / 120424h, |80h (901186C0). 100000h is added by the shim, 20000h isn't:
  it only lets Live errors through (8199C838 end), and the page asks for the Live state itself afterwards.
- XamUserLogon(xuids, 424h) for guests and (xuids, 23h) to leave Live; 8199C630 fills the same array; xam 17559 uses 23h itself (81712D7C). CONFIRMED
- XamProfileEnumerate: 392 bytes per profile, same fields (816D7950 / 81928140). CONFIRMED
- Pass code: account +38h, four key codes; both key tables equal (901017F0 / 90102A60). Checked in the page, nothing written. CONFIRMED

- XamUserGetUserTenure (963) lost its overlapped in 17559 and waits (816D9828): the shim sends the same message with it. The values aren't used.

## Server requests
61E (after error 80151200): same request and answer, same sizes. 61F: same. 62D (account notices): answer 346 -> 556 bytes with another layout, and its failure
path signs out of Live (901046B8): suppressed through shim 534, the only use of that call. 503 needs nothing here.

## Not there any more / not possible
17559's page also asks for a password or code again (XamShowTFAUI, credentials), syncs the profile (XamUserProfileSync) and offers the cloud. 9199's can't: such a profile
signs in locally and the page shows its "couldn't connect to Live" text. xam then gives 80151011, 80151012 or 80151103 (8199C838 end);
pages/signin.inl remembers it and 17559's page opens from the next request on, until the next power-on.
Notices 8..11 and 13 of request 61E restart into the dashboard with commands 1 and 13 (90104748, 9010601C); 17559's dashboard was not checked for them.
