# deviceselector.xex
9199: XamShowDeviceSelectorUI(user, type, flags, bytes, &device, overlapped) 81917F30 -> 2100B -> 81918F50 (takes the only device itself) -> XamAppLoad("deviceselector.xex", user, p, 32, overlapped).
17559: same call 816C5300, Kinect 816C5328, both 816C51E8 -> 2100B -> 816C7230 -> XamAppLoad(.., p[1], p, 40, overlapped). CONFIRMED

| 9199 | 17559 | |
|---|---|---|
| - | +00 | Kinect tracking id |
| +00 | +04 | user |
| +04 | +08 | content type |
| +08 | +0C | flags (40000h hide the cloud, 80000h: new) |
| +0C | - | 0 |
| +10 | +10 | bytes needed, 8 |
| +18 | +18 | DWORD* result |
| +1C | +1C | overlapped |
| - | +20 | Kinect |

Result: device id through the pointer (916D3438 = 916D4D70), then XMsgCompleteIORequest(overlapped, 1627 or 0, code): 0, 1223 back, 112 full. Same.

17559's page is kept for: Kinect (+20h), data centre mode, flag 10000h (drives that aren't set up yet: 17559 leaves out bad ones and
checks no size, 916D3CE8 and 916D6130; 9199 does neither), and whenever the title could use the cloud (flag 40000h not set, content type allowed by
XamNetworkStorageIsSupportedContentType, title not hidden, XamNetworkStorageGetStatus 1, 2 or 4). Choosing the cloud needs its checks (sign in, privilege, sync; 916D5DF0).

## Structures
- XDEVICE_DATA 80 bytes, 3 per call: same. Enumerator flags 10000000h / 94000000h, |1000000h, |40000000h: same. The cloud is type 2 with 400000h: 9199 would list it as
  a memory unit and hand it out unchecked. The 592 shim drops it, type 4, and in mode 8000h what 17559 drops too.
- Sizes are 64 bit and shown as doubles: above 32 GB nothing overflows. The page itself writes nothing to a device.
- XamPackageManagerHasExtendedPartition(device, BOOL*) got a third pointer it stores through (816E8DF8): without the shim it is left-over r5.
- Names: XamContentGetDeviceData still gives the English defaults 9199 compares with. USB drives show "USB Storage" untranslated, as in 9199.
- "Clear space" restarts into the dashboard with command 4 {0, 4, user, device}: same in 17559 (916D4318).
