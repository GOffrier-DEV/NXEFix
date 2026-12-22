// build.py --timing only: once, before the first rip, what the drive can do. About two minutes; the lines "CD drive" of HDD:\cdrip.log.
// The speeds are the kernel's 1 to 4 (SataCdRomStartSetSpindleSpeed, 24084). 9199's dash installs games at 4 and otherwise leaves 2 behind.
#pragma once
void LogCdDiagnostic(const char* text, HRESULT status = S_OK);
struct DriveName { USHORT length, room; const char* text; };
struct DriveObject { HANDLE root; DriveName* name; ULONG attributes; };
struct DriveStatus { LONG status; ULONG_PTR information; };
extern "C" LONG NTAPI NtOpenFile(HANDLE*, ULONG, DriveObject*, DriveStatus*, ULONG, ULONG);
extern "C" LONG NTAPI NtDeviceIoControlFile(HANDLE, HANDLE, void*, void*, DriveStatus*, ULONG, void*, ULONG, void*, ULONG);

static LONG Control(HANDLE drive, ULONG code, void* in, DWORD inSize, void* out, DWORD outSize, DWORD* got = NULL)
{
    DriveStatus io = {};
    LONG status = NtDeviceIoControlFile(drive, NULL, NULL, NULL, &io, code, in, inSize, out, outSize);
    if (!status) status = io.status;
    if (got) *got = (DWORD)io.information;
    return status;
}
static LONG Command(HANDLE drive, const BYTE* cdb, int length, void* data, DWORD size, BYTE* sense)     // SCSI pass-through; 1: the drive says no, see sense
{
    struct { USHORT length; BYTE none[5], in; ULONG size, time; void* data; BYTE cdb[16]; } request = { 36, {}, 1, size, 0, data, {} };
    memcpy(request.cdb, cdb, length);
    memset(sense, 0, 18);
    DWORD got;
    const LONG status = Control(drive, 0x4D014, &request, sizeof(request), sense, 18, &got);
    return status ? status : got == 18;
}
static LONG ReadRaw(HANDLE drive, DWORD lba, DWORD sectors, void* data)
{
    struct { LARGE_INTEGER at; ULONG sectors, mode; } request;
    request.at.QuadPart = (LONGLONG)lba * 2048;
    request.sectors = sectors;
    request.mode = 2;
    return Control(drive, 0x2403E, &request, sizeof(request), data, sectors * 2352);
}
static DWORD Sum(DWORD sum, const void* data, DWORD bytes) { for (DWORD i = 0; i < bytes / 4; i++) sum = (sum ^ ((const DWORD*)data)[i]) * 16777619u; return sum; }
static void Speed(HANDLE drive, const char* what, char* line, size_t room)
{
    DWORD s[4] = {};
    const LONG status = Control(drive, 0x240A8, NULL, 0, s, sizeof(s));
    sprintf_s(line, room, "CD drive %s: speed %u, wanted %u, most %u, set %u (%08X)", what, (unsigned)s[0], (unsigned)s[1], (unsigned)s[2], (unsigned)s[3], (unsigned)status);
    LogCdDiagnostic(line);
}
static void TimeReads(CdRip* r, HANDLE drive, BYTE* data, DWORD speed, DWORD start, DWORD end, DWORD size, char* line, size_t room)
{
    enum { WARM = 20 * 48, TIMED = 40 * 48 };
    static const char* const kPlace[] = { "inside", "middle", "outside" };
    for (int place = 0; place < 3 && !r->quit && !r->cancel; place++) {
        if (end - start < 4 * (WARM + TIMED)) return;
        const DWORD at = start + (end - start - WARM - TIMED - 600) / 2 * place;
        DWORD bad = 0, sum = 2166136261u, slowest = 0;
        for (DWORD i = 0; i < WARM; i += size) if (ReadRaw(drive, at + i, size, data)) bad++;
        const DWORD began = GetTickCount();
        for (DWORD i = 0; i < TIMED && !r->quit && !r->cancel; i += size) {
            const DWORD n = TIMED - i < size ? TIMED - i : size, asked = GetTickCount();
            if (ReadRaw(drive, at + WARM + i, n, data)) bad++;
            else sum = Sum(sum, data, n * 2352);
            if (GetTickCount() - asked > slowest) slowest = GetTickCount() - asked;
        }
        const DWORD took = GetTickCount() - began;
        sprintf_s(line, room, "CD drive at %u, %u sectors a request, %s: %u sectors in %u ms (%u.%ux), slowest %u ms, %u bad, sum %08X", (unsigned)speed, (unsigned)size,
            kPlace[place], (unsigned)TIMED, (unsigned)took, (unsigned)(TIMED * 1000 / 75 / (took + 1)), (unsigned)(TIMED * 10000 / 75 / (took + 1) % 10), (unsigned)slowest, (unsigned)bad, (unsigned)sum);
        LogCdDiagnostic(line);
    }
}
static void MeasureDrive(CdRip* r)
{
    static bool done;
    if (done) return;
    done = true;
    static const char path[] = "\\Device\\Cdrom0";
    DriveName name = { sizeof(path) - 1, sizeof(path), path };
    DriveObject object = { NULL, &name, 0x40 };
    DriveStatus io = {};
    HANDLE drive = NULL;
    if (NtOpenFile(&drive, FILE_READ_DATA | SYNCHRONIZE, &object, &io, FILE_SHARE_READ | FILE_SHARE_WRITE, 0x20) || io.status) return;
    BYTE* data = (BYTE*)malloc(0x20000), sense[18];
    char line[340];
    if (data) {
        disc360_drive_info info = {};
        disc360_drive* d;
        if (disc360_drive_open(&d) == S_OK) { disc360_drive_get_info(d, &info); disc360_drive_close(d); }
        sprintf_s(line, sizeof(line), "CD drive \"%s\" \"%s\" \"%s\", offset %d", info.vendor, info.product, info.revision, (int)r->offset);
        LogCdDiagnostic(line);
        // Mode page 2A: bit 4 of byte 5 is C2, 8 and 9 the highest speed in KB/s, 14 and 15 the present one; behind 8 bytes of a header
        static const BYTE page[] = { 0x5A, 0, 0x2A, 0, 0, 0, 0, 0, 36, 0 };
        memset(data, 0, 36);
        LONG status = Command(drive, page, sizeof(page), data, 36, sense);
        int n = sprintf_s(line, sizeof(line), "CD drive page 2A (%08X, %02X %02X):", (unsigned)status, sense[2], sense[12]);
        for (int i = 0; i < 36; i++) n += sprintf_s(line + n, sizeof(line) - n, " %02X", data[i]);
        LogCdDiagnostic(line);

        const DWORD start = r->audio.tracks[0].start_lba, end = r->audio.tracks[r->audio.count - 1].end_lba;
        DWORD before[4] = {};
        Control(drive, 0x240A8, NULL, 0, before, sizeof(before));
        Speed(drive, "before", line, sizeof(line));
        TimeReads(r, drive, data, before[0], start, end, 48, line, sizeof(line));
        for (DWORD speed = 2; speed <= 4 && !r->quit && !r->cancel; speed++) {
            DWORD set = speed, most = 0;
            status = Control(drive, 0x24084, &set, 4, &most, 4);
            sprintf_s(line, sizeof(line), "CD drive told %u: %08X, most %u", (unsigned)speed, (unsigned)status, (unsigned)most);
            LogCdDiagnostic(line);
            TimeReads(r, drive, data, speed, start, end, 48, line, sizeof(line));
            Speed(drive, "then", line, sizeof(line));
        }
        if (!r->quit && !r->cancel) TimeReads(r, drive, data, 4, start, end, 12, line, sizeof(line));
        if (before[0]) Control(drive, 0x24084, before, 4, before + 1, 4);
        // READ CD as the kernel sends it (type CD-DA, everything of the sector) and the C2 bits: 2352 + 294 bytes
        const DWORD at = start + (end - start) / 2;
        BYTE read[12] = { 0xBE, 4, (BYTE)(at >> 24), (BYTE)(at >> 16), (BYTE)(at >> 8), (BYTE)at, 0, 0, 16, 0xF2, 0, 0 };
        memset(data, 0xEE, 0x20000);
        status = Command(drive, read, sizeof(read), data, 16 * 2646, sense);
        DWORD bits = 0, sum = 2166136261u, plain = 2166136261u;
        for (int i = 0; i < 16; i++) {
            sum = Sum(sum, data + i * 2646, 2352);
            for (int j = 0; j < 294; j++) for (BYTE b = data[i * 2646 + 2352 + j]; b; b &= b - 1) bits++;
        }
        const LONG again = ReadRaw(drive, at, 16, data);
        for (int i = 0; i < 16; i++) plain = Sum(plain, data + i * 2352, 2352);
        sprintf_s(line, sizeof(line), "CD drive with C2: %08X (%02X %02X %02X), %u bits set, sum %08X, without %08X (%08X)", (unsigned)status, sense[2], sense[12], sense[13],
            (unsigned)bits, (unsigned)sum, (unsigned)plain, (unsigned)again);
        LogCdDiagnostic(line);
        free(data);
    }
    CloseHandle(drive);
}
