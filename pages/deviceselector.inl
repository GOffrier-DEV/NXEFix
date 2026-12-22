// deviceselector.xex 9199 on xam 17559. It writes nothing to a device: the choice goes back through a pointer.
// Log: E9000036 opened {flags, content type}, 37 done {0, 1223 back or 112 full, device}.

#define DEVICE_PAGE (*(BYTE**)0x916D616C)                           // +60 flags, +70 where the choice goes
struct Device { DWORD id, type; ULONGLONG bytes, free; WCHAR name[28]; };
static bool DeviceWanted(DWORD type)        // as 17559's page (916D3C10): the cloud, and what it leaves out itself
{
    DWORD kind = type & 0x1F, sub = type & 0xFF0000;
    if (kind == 4 || (kind == 2 && sub == 0x400000)) return false;
    return !(*(DWORD*)(DEVICE_PAGE + 0x60) & 0x8000) || (kind == 2 && (sub == 0x10000 || sub == 0x20000 || sub == 0x40000));
}
static DWORD DeviceEnumerate(HANDLE list, DWORD flags, Device* to, DWORD size, DWORD* count, void* overlapped)
{
    for (;;) {                              // the page stops at the first empty answer
        DWORD r = ((DWORD (*)(HANDLE, DWORD, void*, DWORD, DWORD*, void*))0x816F1070)(list, flags, to, size, count, overlapped);
        if (r || !*count) return r;
        DWORD n = 0;
        for (DWORD i = 0; i < *count; i++) if (DeviceWanted(to[i].type)) { if (n != i) to[n] = to[i]; n++; }
        if (n) { *count = n; return 0; }
    }
}
// 17559 has a third argument, a DWORD for the size, and refuses the call without it (816E8E0C). 9199 always reckons with 128 MB
static int DeviceExtended(DWORD device, BOOL* has)
{
    DWORD size = 0;
    int r = ((int (*)(DWORD, BOOL*, DWORD*))0x816E8DF8)(device, has, &size);
    if (r >= 0 && size < 0x08000000) *has = FALSE;
    return r;
}
static int DeviceDone(void* overlapped, DWORD result, DWORD error, DWORD length)
{
    const DWORD* choice = *(const DWORD**)(DEVICE_PAGE + 0x70);
    LogNotify(0xE9000037, error, !error && choice ? *choice : 0);
    return ((int (*)(void*, DWORD, DWORD, DWORD))0x816A2588)(overlapped, result, error, length);
}

static const Shim kDeviceSelector[] = {
    { 501, (void*)DeviceDone }, { 592, (void*)DeviceEnumerate }, { 1605, (void*)DeviceExtended },
};

// 17559: {tracking id, user, content type, flags, bytes (8), result, overlapped, Kinect}
// 9199:  {user, content type, flags, 0, bytes (8), result, overlapped}
static const DWORD* OpenDeviceSelector(const DWORD* p, DWORD* r)
{
    if (!p) return No;
    LogNotify(0xE9000036, p[3], p[2]);
    if (p[8] || ((int (*)())0x8168AF28)()) return No;                       // Kinect, XamIsDataCenterMode
    if (p[3] & 0x10000) return No;          // drives that aren't set up yet. 17559 leaves out the bad ones and checks no size
                                            // (916D3CE8, 916D6130), 9199 does neither
    if (!(p[3] & 0x40000) && p[1] < 4 && ((int (*)(DWORD))0x816A4540)(p[2]) &&
        !((int (*)(DWORD))0x816A49F8)(((DWORD (*)())0x816E03B8)())) {       // the title may see the cloud
        DWORD status = 0, more[2] = { 0, 0 };
        if (((int (*)(DWORD, DWORD*, DWORD*))0x816A6920)(p[1], &status, more) >= 0 && (status == 1 || status == 2 || status == 4)) return No;
    }
    r[0] = p[1]; r[1] = p[2]; r[2] = p[3] & ~0xC0000;                       // the two are new
    memcpy(r + 4, p + 4, 16);
    return r;
}
