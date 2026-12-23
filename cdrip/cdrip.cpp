// cdrip.xex: the CD in the drive to HDD:\Music as WAV, FLAC or Opus, see cdrip.h. The work is lib360disc's.
// One thread of ours leads through reading the disc, the lookup and the ripping; the calls of the host only leave
// orders for it and copy what it has found. Everything it shares with them is under CdRip::lock.
#include "cdrip.h"
#include <lib360disc/cd_extract.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "names.h"
#ifndef DISC360_THREAD
#define DISC360_THREAD(name) ((void)0)              // build.py --timing: stacks.h
#endif

enum { READ_THREAD = 5, ENCODE_THREAD = 4, OPUS_THREADS = 1 << 2 | 1 << 3 | 1 << 4 };      // hardware threads: the dash draws on core 0
enum { MOST = 64, ASK = -2, NOBODY = -1, SMALL = 0, LARGE = 1, STACK = 64 * 1024 };      // the deepest way, through TLS and xam, is about 40 KB

struct CdRip {
    CRITICAL_SECTION lock;
    HANDLE wake, thread;
    volatile bool quit, cancel;
    CdRipState state;

    disc360_toc toc, audio;                         // as the drive has it; its audio tracks without the gap before a data session
    bool data;                                      // has tracks that aren't audio
    int32_t offset;                                 // the drive's, in samples
    disc360_cd_text* text;                          // what the disc itself says, NULL without
    disc360_cd_lookup* lookup;                      // the editions and the chosen one's details, or while ripping AccurateRip
    disc360_musicbrainz_edition_details* editions;  // MOST of them. An index stays with its release for good
    disc360_musicbrainz_metadata* album;            // of the chosen edition or CD-TEXT, NULL without
    LONG wanted;                                    // ASK, NOBODY or an edition: what ChooseEdition was told
    volatile bool again;                            // .. and that it was
    bool clock;                                     // the servers' certificates aren't valid at the console's date

    // Covers to look at. The small and the large ones have a thread each, so that they wait for nothing else
    struct Fetcher { CdRip* r; HANDLE wake, stop, thread; LONG wanted; bool busy; } fetch[2];
    struct { uint8_t* data; DWORD size; bool known; } covers[MOST];
    struct { uint8_t* data; DWORD size; LONG index; } big;      // the edition the large one is of, -1: none yet
    HANDLE stop;                                    // gives up the cover for the files
    struct { char id[37]; uint8_t* data; DWORD size; bool none; } best;     // that cover; none: there isn't one

    volatile bool start;                            // an order
    DWORD asked;                                    // when it came
    char root[MAX_PATH];
    CdRipFormat format;
    ULONGLONG mask, behind;                         // songs 1 to 64, 65 to 128
    disc360_cd_extract* job;
    disc360_cd_extract_track_report report[DISC360_MAX_TRACKS];
    DWORD reports, checked;                         // finished tracks; those AccurateRip was asked about
    uint8_t song[DISC360_MAX_TRACKS];               // CdRipSongStatus, in the order of the disc
    DWORD percent;                                  // of the reading of state.track
};

static volatile LONG g_open;                        // lib360disc does one disc at a time

struct Lock {
    CdRip* r;
    explicit Lock(CdRip* rip) : r(rip) { EnterCriticalSection(&r->lock); }
    ~Lock() { LeaveCriticalSection(&r->lock); }
};

static void Status(CdRip* r, CdRipStatus status, HRESULT error = S_OK)
{
    Lock lock(r);
    r->state.status = status;
    r->state.error = error;
}

// ---- texts ----
static const char* Country(const char* code)        // MusicBrainz' own codes; the rest are ISO's
{
    return !strcmp(code, "XE") ? "Europe" : !strcmp(code, "XW") ? "Worldwide" : code;
}
static void Describe(const disc360_musicbrainz_edition_details& d, CdRipEdition* e, bool barcode)
{
    char line[600];
    const char* const parts[] = { d.date, Country(d.country), d.label, d.catalog, d.media, d.disambiguation, barcode ? d.barcode : "" };
    line[0] = 0;
    for (const char* part : parts) {
        if (!*part) continue;
        if (line[0]) strcat(line, ", ");
        strcat(line, part);
    }
    Widen(e->title, 128, d.title);
    Widen(e->artist, 128, d.artist);
    Widen(e->line, 128, line);
}

// ---- the disc ----
static HRESULT ReadDisc(CdRip* r)
{
    disc360_drive* drive = NULL;
    HRESULT hr = disc360_drive_open(&drive);
    if (hr != S_OK) return disc360_drive_error(hr);
    disc360_drive_info info;
    if (disc360_drive_get_info(drive, &info) == S_OK) disc360_drive_cd_read_offset(&info, &r->offset);
    hr = disc360_drive_read_toc(drive, &r->toc);
    if (hr == S_OK && !r->text && (r->text = (disc360_cd_text*)malloc(sizeof(disc360_cd_text))) != NULL &&
        disc360_drive_read_cd_text(drive, r->text) != S_OK) {
        free(r->text);
        r->text = NULL;
    }
    disc360_drive_close(drive);
    if (hr != S_OK) return disc360_drive_error(hr);
    r->audio.count = 0;
    r->data = false;
    for (DWORD i = 0; i < r->toc.count; i++) {
        disc360_track track = r->toc.tracks[i];
        if (track.is_data) { r->data = true; continue; }
        track.end_lba = disc360_toc_audio_end(&r->toc, i);
        r->audio.tracks[r->audio.count++] = track;
    }
    return r->audio.count ? S_OK : HRESULT_FROM_WIN32(ERROR_UNRECOGNIZED_MEDIA);
}
static void SetAlbum(CdRip* r, disc360_musicbrainz_metadata* album)
{
    Lock lock(r);
    if (r->album) free((void*)r->album->cover);
    free(r->album);
    r->album = album;
}
static void FromCdText(CdRip* r)
{
    const disc360_cd_text& text = *r->text;
    auto* album = (disc360_musicbrainz_metadata*)calloc(1, sizeof(disc360_musicbrainz_metadata));
    if (!album) return;
    Latin(album->album, sizeof(album->album), text.titles[0]);
    Latin(album->artist, sizeof(album->artist), text.performers[0]);
    strcpy(album->metadata_source, "CD-TEXT");
    album->disc_number = 1;
    album->track_count = r->audio.count;
    for (DWORD i = 0; i < r->audio.count; i++) {
        const DWORD number = r->audio.tracks[i].number;
        Latin(album->tracks[i].title, sizeof(album->tracks[i].title), text.titles[number]);
        Latin(album->tracks[i].artist, sizeof(album->tracks[i].artist), text.performers[number]);
        if (!album->tracks[i].artist[0]) strcpy(album->tracks[i].artist, album->artist);
    }
    SetAlbum(r, album);
}

// ---- the lookup ----
static void Details(const disc360_musicbrainz_metadata& m, disc360_musicbrainz_edition_details* d)
{
    memset(d, 0, sizeof(*d));
    strcpy(d->release_id, m.release_id);
    strcpy(d->title, m.album);
    strcpy(d->artist, m.artist);
    strcpy(d->date, m.date);
    strcpy(d->country, m.country);
    strncpy(d->label, *m.label ? m.label : m.labels, sizeof(d->label) - 1);
    strncpy(d->catalog, *m.catalog ? m.catalog : m.catalogs, sizeof(d->catalog) - 1);
    strcpy(d->barcode, m.barcode);
    strcpy(d->media, m.media);
    strcpy(d->disambiguation, m.disambiguation);
}
static LONG Find(CdRip* r, const char* id)          // under the lock
{
    for (DWORD i = 0; i < r->state.editions; i++) if (!strcmp(r->editions[i].release_id, id)) return i;
    return -1;
}
static LONG AddEdition(CdRip* r, const disc360_musicbrainz_edition_details& d)      // or what is new about it. Under the lock
{
    LONG at = Find(r, d.release_id);
    if (at < 0 && r->state.editions < MOST) at = r->state.editions++;
    if (at >= 0) r->editions[at] = d;
    return at;
}
static bool Similar(CdRip* r, LONG index) { return index >= 0 && !strcmp(r->editions[index].disambiguation, "similar disc"); }     // under the lock
static bool Keep(CdRip* r, const disc360_musicbrainz_metadata* found)     // it goes with the lookup
{
    auto* album = (disc360_musicbrainz_metadata*)malloc(sizeof(disc360_musicbrainz_metadata));
    if (!album) return false;
    *album = *found;
    album->cover = NULL;
    if (found->cover && found->cover_bytes) {
        uint8_t* cover = (uint8_t*)malloc(found->cover_bytes);
        if (cover) memcpy(cover, found->cover, found->cover_bytes);
        album->cover = cover;
    }
    if (!album->cover) album->cover_bytes = 0;
    disc360_musicbrainz_edition_details d;
    Details(*album, &d);
    SetAlbum(r, album);
    Lock lock(r);
    if (Find(r, d.release_id) < 0) AddEdition(r, d);        // the only one there is
    return true;
}
static void CloseLookup(CdRip* r)                   // waits for its thread, so not under the lock
{
    disc360_cd_lookup* lookup;
    {
        Lock lock(r);
        lookup = r->lookup;
        r->lookup = NULL;
    }
    disc360_cd_lookup_close(lookup);
}
static bool OpenLookup(CdRip* r, uint32_t services)
{
    Lock lock(r);
    return !r->quit && !r->cancel && disc360_cd_lookup_open(&r->audio, services, &r->lookup) == S_OK;
}
enum { PEOPLE = 20000, COVER = 30000 };             // ms at most that the first track waits for them after Start. Nobody waits before
static bool Late(CdRip* r, DWORD began, DWORD limit) { Lock lock(r); return GetTickCount() - (r->start ? r->asked : began) >= (r->start ? limit : COVER); }
static CdRipLookup AskFor(CdRip* r, LONG wanted, bool more = false, DWORD began = 0)      // more: about the edition it has
{
    if (wanted == NOBODY) return CDRIP_NO_MATCH;
    // The identifier of a disc that starts with data isn't known to lib360disc
    if (r->audio.tracks[0].number != 1) return CDRIP_NO_MATCH;
    // The people are for the files only: the names don't wait for them, Complete() asks. It needs CUETools no more if MusicBrainz knows the edition
    uint32_t services = DISC360_LOOKUP_MUSICBRAINZ | DISC360_LOOKUP_KEEP;
    if (!more) services |= DISC360_LOOKUP_NO_PEOPLE;
    if (!more || strcmp(r->album->metadata_source, "MusicBrainz")) services |= DISC360_LOOKUP_CTDB;
    bool similar;
    {
        Lock lock(r);
        similar = !more && Similar(r, wanted);
    }
    if (similar) services |= DISC360_LOOKUP_SIMILAR;    // MusicBrainz may know the disc by now, and would leave out what was chosen
    if (!OpenLookup(r, services)) return CDRIP_OFFLINE;
    ULONGLONG listed = 0;                           // the editions this lookup has
    const DWORD started = GetTickCount();
    disc360_cd_lookup_state s = {};
    for (bool told = false;;) {
        WaitForSingleObject(r->wake, 50);
        Lock lock(r);
        if (r->again && !told && !more && r->wanted >= 0 && ((listed >> r->wanted & 1) || Similar(r, r->wanted) == similar)) {
            wanted = r->wanted;                     // the answer this lookup is waiting for
            r->again = false;
            if (!r->quit) ResetEvent(r->stop);      // that came with it: the cover would be given up at once
        }
        if (r->again || r->cancel || r->quit) break;        // something else than what it is about
        if (more && Late(r, began, PEOPLE)) break;
        if (disc360_cd_lookup_get_state(r->lookup, &s) != S_OK) return CDRIP_OFFLINE;
        const bool choose = s.musicbrainz == DISC360_CD_LOOKUP_CHOOSE_EDITION;
        for (DWORD i = 0; i < s.edition_count; i++) {       // it still learns about them after the choice
            disc360_musicbrainz_edition_details d;
            if (disc360_cd_lookup_get_edition_details(r->lookup, i, &d) != S_OK) continue;
            const LONG at = AddEdition(r, d);
            if (at >= 0) listed |= 1ull << at;
            if (choose && wanted >= 0 && !told && !strcmp(d.release_id, r->editions[wanted].release_id))
                told = disc360_cd_lookup_choose_edition(r->lookup, i) == S_OK;
        }
        if (choose) {
            if (wanted == ASK) {
                r->state.lookup = CDRIP_FOUND;
                r->state.status = CDRIP_CHOOSE_EDITION;
            } else if (!told && GetTickCount() - started > 30000) break;        // it isn't there any more
        } else if (s.musicbrainz != DISC360_CD_LOOKUP_PENDING) break;
    }
    r->clock = s.clock_wrong != 0;
    CdRipLookup result = s.musicbrainz == DISC360_CD_LOOKUP_UNAVAILABLE ? CDRIP_OFFLINE : CDRIP_NO_MATCH;
    const disc360_musicbrainz_metadata* found = r->again ? NULL : disc360_cd_lookup_get_metadata(r->lookup);
    if (found && Keep(r, found)) result = CDRIP_FOUND;
    return result;
}
static void LookUp(CdRip* r)
{
    CdRipLookup result;
    do {
        CloseLookup(r);
        LONG wanted;
        {
            Lock lock(r);
            wanted = r->wanted;
            r->again = false;
            r->state.status = CDRIP_LOOKING_UP;
            r->clock = false;
            ResetEvent(r->stop);
        }
        SetAlbum(r, NULL);
        result = AskFor(r, wanted);
        CloseLookup(r);
        if (!r->album && r->text) FromCdText(r);
    } while (r->again && !r->quit);
    Lock lock(r);
    r->state.lookup = result;
    r->state.error = result == CDRIP_OFFLINE && r->clock ? HRESULT_FROM_WIN32(ERROR_TIME_SKEW) : S_OK;
    r->state.status = r->cancel ? CDRIP_CANCELLED : r->again ? CDRIP_LOOKING_UP : CDRIP_READY;
}

static void Complete(CdRip* r, DWORD began)         // MusicBrainz is often busy: what it had no time for, people or all
{
    DWORD pause = 0;
    while (r->album && r->album->incomplete && r->album->release_id[0] && (r->start || GetTickCount() - began < 10000) && !Late(r, began, PEOPLE)) {
        if (WaitForSingleObject(r->stop, pause) != WAIT_TIMEOUT || r->quit || r->cancel || r->again) return;
        pause = 2000;
        LONG index;
        const uint8_t* cover;
        uint32_t bytes, png;
        {
            Lock lock(r);
            index = Find(r, r->album->release_id);
            cover = r->album->cover;                // it stays with the new one
            bytes = r->album->cover_bytes;
            png = r->album->cover_is_png;
            r->album->cover = NULL;
        }
        CloseLookup(r);                             // the rip before this one has left AccurateRip's
        if (index >= 0) AskFor(r, index, true, began);
        CloseLookup(r);
        Lock lock(r);
        r->album->cover = cover;
        r->album->cover_bytes = bytes;
        r->album->cover_is_png = png;
        if (index < 0) return;
    }
}

// ---- covers ----
static bool ShownCover(CdRip* r)                    // the one the popup has of this edition
{
    Lock lock(r);
    const LONG i = Find(r, r->best.id);
    if (i < 0) return false;
    const bool large = r->big.index == i && r->big.data;
    const uint8_t* from = large ? r->big.data : r->covers[i].data;
    const DWORD size = large ? r->big.size : r->covers[i].size;
    r->best.data = from ? (uint8_t*)malloc(size) : NULL;
    if (!r->best.data) return false;
    memcpy(r->best.data, from, size);
    r->best.size = size;
    return true;
}
static DWORD WINAPI BestCover(void* context)        // for the files, while the user still looks at the names. Only Prepare() lets it run
{
    CdRip* r = (CdRip*)context;
    DISC360_THREAD("cover for files");
    static const uint32_t kPixels[] = { 1200, 500, 250 };   // the originals can have many megabytes, and every track gets it
    do {
        int missing = 0;
        for (int i = 0; i < 3; i++) {
            uint32_t bytes;
            const HRESULT hr = disc360_cd_fetch_cover(r->best.id, kPixels[i], r->stop, &r->best.data, &bytes);
            if (hr == E_ABORT) return 0;
            if (hr == S_OK) { r->best.size = bytes; return 0; }
            if (hr == S_FALSE) missing++;
            else if (ShownCover(r)) return 0;       // the server is slow or gone: better that one than none
        }
        if (missing == 3) { r->best.none = true; return 0; }        // don't ask again
    } while (WaitForSingleObject(r->stop, 1000) == WAIT_TIMEOUT);
    return 0;
}
static void Prepare(CdRip* r)                       // what the files still need. Both servers at the same time, and not for longer than COVER
{
    const DWORD began = GetTickCount();
    HANDLE thread = NULL;
    disc360_musicbrainz_metadata* album = r->album;
    if (album && album->release_id[0] && !album->cover && album->cover_is_png != 2 && !Late(r, began, COVER)) {
        memset(&r->best, 0, sizeof(r->best));
        strcpy(r->best.id, album->release_id);
        thread = CreateThread(NULL, STACK, BestCover, r, CREATE_SUSPENDED, NULL);
        if (thread) {
            XSetThreadProcessor(thread, READ_THREAD);
            ResumeThread(thread);
        }
    }
    Complete(r, began);
    if (!thread) return;
    while (WaitForSingleObject(thread, 50) == WAIT_TIMEOUT && !Late(r, began, COVER)) {}
    SetEvent(r->stop);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    if (!r->best.data && !r->best.none) ShownCover(r);
    Lock lock(r);
    if (!r->quit && !r->cancel && !r->again) ResetEvent(r->stop);       // it was this function's
    if (!r->album) disc360_cd_free_cover(r->best.data);
    else {
        r->album->cover = r->best.data;             // malloc'd as well
        r->album->cover_bytes = r->best.size;
        r->album->cover_is_png = r->best.none ? 2 : r->best.data && r->best.data[0] == 0x89;
    }
    r->best.data = NULL;
}
static DWORD WINAPI Covers(void* context)
{
    auto* f = (CdRip::Fetcher*)context;
    CdRip* r = f->r;
    const bool large = f == &r->fetch[LARGE];
    DISC360_THREAD(large ? "large covers" : "small covers");
    int tries = 0;
    for (;;) {
        char id[37];
        LONG index;
        {
            Lock lock(r);
            if (r->quit) return 0;
            index = f->wanted;
            f->busy = index >= 0 && (large ? r->big.index != index : !r->covers[index].known);
            if (f->busy) {
                strcpy(id, r->editions[index].release_id);
                ResetEvent(f->stop);
            }
        }
        if (!f->busy) {
            WaitForSingleObject(f->wake, INFINITE);
            continue;
        }
        uint8_t* data;
        uint32_t size;
        const HRESULT hr = disc360_cd_fetch_cover(id, large ? 500 : 250, f->stop, &data, &size);
        if (hr == E_FAIL && ++tries < 3 && WaitForSingleObject(f->stop, 1000) == WAIT_TIMEOUT) continue;
        tries = 0;
        Lock lock(r);
        f->busy = false;
        if (hr == E_ABORT || (hr == E_FAIL && f->wanted != index)) continue;     // given up for another one: it stays unknown
        if (large) {
            disc360_cd_free_cover(r->big.data);
            r->big.data = data;
            r->big.size = size;
            r->big.index = index;
        } else {
            r->covers[index].data = data;
            r->covers[index].size = size;
            r->covers[index].known = true;
        }
    }
}
static HRESULT Cover(CdRip* r, int kind, DWORD index, void* data, DWORD room, DWORD* size)
{
    if (!r || !size || (!data && room)) return E_INVALIDARG;
    *size = 0;
    Lock lock(r);
    if (index >= r->state.editions) return E_INVALIDARG;
    auto& f = r->fetch[kind];
    if (f.wanted != (LONG)index) {
        if (!f.thread) {
            if (!f.wake) f.wake = CreateEvent(NULL, FALSE, FALSE, NULL);
            if (!f.stop) f.stop = CreateEvent(NULL, TRUE, FALSE, NULL);
            f.r = r;
            if (f.wake && f.stop) f.thread = CreateThread(NULL, STACK, Covers, &f, CREATE_SUSPENDED, NULL);
            if (!f.thread) return E_OUTOFMEMORY;
            XSetThreadProcessor(f.thread, READ_THREAD);
            ResumeThread(f.thread);
        }
        f.wanted = index;
        if (f.busy) SetEvent(f.stop);               // the one before is given up
        SetEvent(f.wake);
    }
    const bool known = kind == LARGE ? r->big.index == (LONG)index : r->covers[index].known;
    const uint8_t* from = kind == LARGE ? r->big.data : r->covers[index].data;
    if (!known) return E_PENDING;
    if (!from) return S_FALSE;
    *size = kind == LARGE ? r->big.size : r->covers[index].size;
    if (!data) return S_OK;
    if (room < *size) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    memcpy(data, from, *size);
    return S_OK;
}
static HRESULT GetCover(CdRip* r, DWORD index, void* data, DWORD room, DWORD* size) { return Cover(r, SMALL, index, data, room, size); }
static HRESULT GetLargeCover(CdRip* r, DWORD index, void* data, DWORD room, DWORD* size) { return Cover(r, LARGE, index, data, room, size); }

// ---- AccurateRip ----
static void Verify(CdRip* r)                        // what AccurateRip says about the tracks finished so far
{
    Lock lock(r);
    disc360_cd_lookup_state s;
    if (!r->lookup || disc360_cd_lookup_get_state(r->lookup, &s) != S_OK || s.accuraterip == DISC360_CD_LOOKUP_PENDING) return;
    for (; r->checked < r->reports; r->checked++) {
        disc360_cd_extract_verification v;
        if (disc360_cd_extract_verify_track(&r->report[r->checked], r->lookup, &v) == S_OK && (v.confidence_v1 || v.confidence_v2)) r->state.verified++;
    }
}

// ---- ripping ----
static bool Wanted(ULONGLONG mask, ULONGLONG behind, DWORD index) { return ((index < 64 ? mask >> index : behind >> (index - 64)) & 1) != 0; }
static bool Exists(const char* path) { return GetFileAttributesA(path) != (DWORD)-1; }
static HRESULT Folder(const char* path, bool* made)
{
    *made = CreateDirectoryA(path, NULL) != 0;
    if (*made) return S_OK;
    const DWORD error = GetLastError(), attributes = GetFileAttributesA(path);
    return attributes != (DWORD)-1 && (attributes & FILE_ATTRIBUTE_DIRECTORY) ? S_OK : HRESULT_FROM_WIN32(error);
}
#ifdef CDRIP_TIMING
#include "measure.h"
#endif
struct Plan {
    disc360_cd_extract_track tracks[DISC360_MAX_TRACKS];
    uint8_t index[DISC360_MAX_TRACKS];              // of these, on the disc
    char names[DISC360_MAX_TRACKS][NAME_MAX_ + 1], partial[MAX_PATH], artist[MAX_PATH], album[MAX_PATH];
    disc360_cd_extract_plan plan;
};
static HRESULT Rip(CdRip* r, Plan& p)
{
    static const char* const kExtension[] = { ".wav", ".flac", ".opus" };
    static const disc360_cd_extract_format kFormat[] = { DISC360_EXTRACT_WAV, DISC360_EXTRACT_FLAC, DISC360_EXTRACT_OPUS };
    const disc360_musicbrainz_metadata* album = r->album;
#ifdef CDRIP_TIMING
    MeasureDrive(r);
#endif
    if (!r->data && !r->lookup) OpenLookup(r, DISC360_LOOKUP_ACCURATERIP);
    ULONGLONG sectors = 0;
    DWORD count = 0;
    for (DWORD i = 0; i < r->audio.count; i++) {
        if (!Wanted(r->mask, r->behind, i)) continue;
        FileName(p.names[count], album, i, r->audio.tracks[i].number, kExtension[r->format]);
        p.index[count] = (uint8_t)i;
        p.tracks[count].number = r->audio.tracks[i].number;
        p.tracks[count].filename = p.names[count];
        sectors += r->audio.tracks[i].end_lba - r->audio.tracks[i].start_lba;
        count++;
    }
    bool madeRoot, madeArtist = false, madeAlbum = false;
    HRESULT hr = Folder(r->root, &madeRoot);
    if (hr != S_OK) return hr;
    // One name for whatever is being written, and one with a 2 for the next song, which begins while this one is finished:
    // after a power cut the next start finds them again
    sprintf_s(p.partial, sizeof(p.partial), "%s\\cdrip.part", r->root);
    char second[MAX_PATH + 1];
    sprintf_s(second, sizeof(second), "%s2", p.partial);
    DeleteFileA(p.partial);
    DeleteFileA(second);
    ULARGE_INTEGER room;
    const ULONGLONG need = r->format == CDRIP_WAV ? sectors * 2352 : r->format == CDRIP_OPUS ? sectors * 320 : 0;
    if (GetDiskFreeSpaceExA(r->root, &room, NULL, NULL) && room.QuadPart < need) return HRESULT_FROM_WIN32(ERROR_DISK_FULL);

    char name[NAME_MAX_ + 1];
    ArtistName(name, album);
    sprintf_s(p.artist, sizeof(p.artist), "%s\\%s", r->root, name);
    if ((hr = Folder(p.artist, &madeArtist)) != S_OK) return hr;
    // Nothing is overwritten: when one of the files is there already, they all go to "Album (2)"
    for (DWORD n = 1;; n++) {
        AlbumName(name, album, r->audio, n);
        sprintf_s(p.album, sizeof(p.album), "%s\\%s", p.artist, name);
        bool taken = false;
        for (DWORD i = 0; i < count && !taken; i++) {
            char path[MAX_PATH];
            sprintf_s(path, sizeof(path), "%s\\%s", p.album, p.names[i]);
            taken = Exists(path);
        }
        if (!taken) break;
        if (n == 99) return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
    }
    hr = Folder(p.album, &madeAlbum);
    if (hr == S_OK) {
        p.plan.options.directory = p.album;
        p.plan.options.sample_offset = r->offset;
        p.plan.options.metadata = album;
        p.plan.format = kFormat[r->format];
        p.plan.tracks = p.tracks;
        p.plan.track_count = count;
        p.plan.read_processor = READ_THREAD;
        p.plan.encode_processor = ENCODE_THREAD;      // never the reader's: the drive would wait for it
        p.plan.opus_processors = OPUS_THREADS;
        p.plan.partial_path = p.partial;
        p.plan.skip_unreadable = 1;                   // as in 9199: its state is 3 then, and the next one comes
        Lock lock(r);
        hr = r->cancel ? S_FALSE : disc360_cd_extract_open_plan(&r->toc, &p.plan, &r->job);
    }
    if (hr == S_OK) {
        disc360_cd_extract_state s;
        DWORD through = 0;                          // the songs before this one are done or have failed
        do {
            WaitForSingleObject(r->wake, 100);
            {
                Lock lock(r);
                disc360_cd_extract_get_state(r->job, &s);
                r->state.track = s.track;
                for (DWORD k = through; k < count; k++) {
                    uint32_t now = DISC360_EXTRACT_WAITING;
                    disc360_cd_extract_get_track_status(r->job, k, &now);
                    r->song[p.index[k]] = (uint8_t)now;
                }
                for (; through < count && r->song[p.index[through]] >= CDRIP_SONG_DONE; through++)
                    if (disc360_cd_extract_get_track_report(r->job, through, &r->report[r->reports]) == S_OK) r->reports++;
                r->state.done = r->reports;
                // the drive is at the next song already while this one is finished
                r->state.trackPercent = s.track && through < count && s.track != p.tracks[through].number ? 99 : s.track_percent;
                r->state.discPercent = s.disc_percent;
                r->percent = s.track_percent;
            }
            Verify(r);
        } while (!s.finished);
        hr = s.result;
        disc360_cd_extract* job;
        {
            Lock lock(r);
            job = r->job;
            r->job = NULL;
            for (uint8_t& song : r->song) if (song == CDRIP_SONG_WORKING) song = CDRIP_SONG_FAILED;      // it ended with this one
        }
        disc360_cd_extract_close(job);
    }
    if (madeAlbum) RemoveDirectoryA(p.album);       // these only go when they are empty
    if (madeArtist) RemoveDirectoryA(p.artist);
    return hr;
}

static DWORD WINAPI Work(void* context)
{
    CdRip* r = (CdRip*)context;
    DISC360_THREAD("Work");
    HRESULT hr = S_OK;
    for (int i = 0; !r->quit && !r->cancel; i++) {  // a disc that was just put in needs a moment
        hr = ReadDisc(r);
        if (hr == S_OK || i == 5) break;
        WaitForSingleObject(r->wake, 1000);
    }
    if (hr != S_OK || !r->audio.count) {
        Status(r, r->cancel ? CDRIP_CANCELLED : CDRIP_FAILED, r->cancel ? S_OK : hr);
    } else {
        {
            Lock lock(r);
            r->state.tracks = r->audio.count;
        }
        LookUp(r);
    }
    bool covered = false;
    while (!r->quit) {
        bool start, again;
        {
            Lock lock(r);
            start = r->start;                       // one that comes during Prepare() is the next turn's, with what is left of its time
            again = r->again;
        }
        if (again) LookUp(r);
        if (again || start || !covered) {           // Start doesn't wait for it, the first track does
            covered = true;
            Prepare(r);
        }
        if (start) {
            r->start = false;
            auto* plan = (Plan*)calloc(1, sizeof(Plan));
            hr = plan ? Rip(r, *plan) : E_OUTOFMEMORY;
            free(plan);
#ifdef CDRIP_TIMING
            StacksMost();
#endif
            Status(r, hr == S_OK ? CDRIP_DONE : hr == S_FALSE ? CDRIP_CANCELLED : CDRIP_FAILED, hr == S_FALSE ? S_OK : hr);
        }
        Verify(r);
        // Rip() and LookUp() may have taken the signal that came with one of these
        DWORD wait;
        {
            Lock lock(r);
            wait = r->quit || r->start || r->again ? 0 : r->lookup && r->checked < r->reports ? 250 : INFINITE;
        }
        if (wait) WaitForSingleObject(r->wake, wait);
    }
    CloseLookup(r);
    return 0;
}

// ---- the interface ----
static void Free(CdRip* r)
{
    if (r->thread) CloseHandle(r->thread);
    if (r->wake) CloseHandle(r->wake);
    DeleteCriticalSection(&r->lock);
    if (r->stop) CloseHandle(r->stop);
    for (auto& f : r->fetch) {
        if (f.thread) CloseHandle(f.thread);
        if (f.wake) CloseHandle(f.wake);
        if (f.stop) CloseHandle(f.stop);
    }
    for (int i = 0; i < MOST; i++) disc360_cd_free_cover(r->covers[i].data);
    disc360_cd_free_cover(r->big.data);
    if (r->album) free((void*)r->album->cover);
    free(r->album);
    free(r->editions);
    free(r->text);
    free(r);
    InterlockedExchange(&g_open, 0);
}
static HRESULT Open(CdRip** out)
{
    if (!out) return E_INVALIDARG;
    *out = NULL;
    if (InterlockedCompareExchange(&g_open, 1, 0)) return HRESULT_FROM_WIN32(ERROR_BUSY);
    CdRip* r = (CdRip*)calloc(1, sizeof(CdRip));
    if (!r) { InterlockedExchange(&g_open, 0); return E_OUTOFMEMORY; }
    InitializeCriticalSection(&r->lock);
    r->wanted = ASK;
    r->fetch[SMALL].wanted = r->fetch[LARGE].wanted = r->big.index = -1;
    r->editions = (disc360_musicbrainz_edition_details*)calloc(MOST, sizeof(*r->editions));
    r->stop = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (r->editions && r->stop) r->wake = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (r->wake) r->thread = CreateThread(NULL, STACK, Work, r, CREATE_SUSPENDED, NULL);
    if (!r->thread) { Free(r); return E_OUTOFMEMORY; }
    XSetThreadProcessor(r->thread, READ_THREAD);
    ResumeThread(r->thread);
    *out = r;
    return S_OK;
}
static HRESULT GetState(CdRip* r, CdRipState* state)
{
    if (!r || !state) return E_INVALIDARG;
    Lock lock(r);
    *state = r->state;
    return S_OK;
}
static HRESULT GetEdition(CdRip* r, DWORD index, CdRipEdition* edition)
{
    if (!r || !edition) return E_INVALIDARG;
    Lock lock(r);
    if (index >= r->state.editions) return E_INVALIDARG;
    bool twin = false;                              // only the barcode is different
    CdRipEdition other;
    Describe(r->editions[index], edition, false);
    for (DWORD i = 0; i < r->state.editions && !twin; i++) {
        if (i == index) continue;
        Describe(r->editions[i], &other, false);
        twin = !memcmp(&other, edition, sizeof(other));
    }
    if (twin) Describe(r->editions[index], edition, true);
    return S_OK;
}
static HRESULT ChooseEdition(CdRip* r, LONG index)
{
    if (!r || index < NOBODY) return E_INVALIDARG;
    Lock lock(r);
    if (index >= (LONG)r->state.editions) return E_INVALIDARG;
    if (r->state.status == CDRIP_RIPPING) return HRESULT_FROM_WIN32(ERROR_BUSY);
    if (r->state.status > CDRIP_RIPPING && !r->state.tracks) return S_FALSE;    // there was no disc
    if (r->wanted == index && (r->state.status == CDRIP_LOOKING_UP || r->state.status == CDRIP_READY)) return S_OK;
    r->wanted = index;
    if (index >= 0 && r->state.status >= CDRIP_READY && r->album && !strcmp(r->album->release_id, r->editions[index].release_id))
        return S_OK;                                // it is the one already
    r->cancel = false;
    if (r->state.status == CDRIP_READING_DISC) return S_OK;                     // the lookup hasn't started
    r->again = true;
    r->state.status = CDRIP_LOOKING_UP;
    SetEvent(r->stop);
    SetEvent(r->wake);
    return S_OK;
}
static HRESULT GetAlbum(CdRip* r, CdRipEdition* edition)
{
    if (!r || !edition) return E_INVALIDARG;
    memset(edition, 0, sizeof(*edition));
    Lock lock(r);
    if (!r->album) return S_FALSE;
    disc360_musicbrainz_edition_details d;
    Details(*r->album, &d);
    Describe(d, edition, false);
    return S_OK;
}
static HRESULT GetTrack(CdRip* r, DWORD index, CdRipTrack* track)
{
    if (!r || !track) return E_INVALIDARG;
    memset(track, 0, sizeof(*track));
    Lock lock(r);
    if (index >= r->state.tracks) return E_INVALIDARG;
    track->seconds = (r->audio.tracks[index].end_lba - r->audio.tracks[index].start_lba) / 75;
    if (!r->album || !r->album->tracks[index].title[0]) return S_FALSE;
    Widen(track->title, 128, r->album->tracks[index].title);
    Widen(track->artist, 128, r->album->tracks[index].artist);
    return S_OK;
}
static HRESULT StartMore(CdRip* r, const char* root, CdRipFormat format, ULONGLONG mask, ULONGLONG behind)
{
    if (!r || !root || (DWORD)format > CDRIP_OPUS) return E_INVALIDARG;
    const size_t length = strlen(root);
    if (!length || length > 100) return E_INVALIDARG;       // two folders and a file of 42 characters follow
    Lock lock(r);
    switch (r->state.status) {
    case CDRIP_RIPPING: return HRESULT_FROM_WIN32(ERROR_BUSY);
    case CDRIP_READING_DISC: case CDRIP_LOOKING_UP: case CDRIP_CHOOSE_EDITION: return E_PENDING;
    default: break;
    }
    if (!r->state.tracks) return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    DWORD total = 0;
    for (DWORD i = 0; i < r->state.tracks; i++) total += Wanted(mask, behind, i);
    if (!total) return E_INVALIDARG;
    strcpy(r->root, root);
    if (root[length - 1] == '\\') r->root[length - 1] = 0;
    r->format = format;
    r->mask = mask;
    r->behind = behind;
    r->reports = r->checked = r->percent = 0;
    memset(r->song, 0, sizeof(r->song));
    r->state.status = CDRIP_RIPPING;
    r->state.error = S_OK;
    r->state.track = r->state.trackPercent = r->state.discPercent = r->state.done = r->state.verified = 0;
    r->state.total = total;
    r->cancel = false;
    ResetEvent(r->stop);
    r->asked = GetTickCount();
    r->start = true;
    SetEvent(r->wake);
    return S_OK;
}
static HRESULT Start(CdRip* r, const char* root, CdRipFormat format, ULONGLONG mask)      // ~0: also those behind the 64
{
    return StartMore(r, root, format, mask, mask == ~0ull ? mask : 0);
}
static HRESULT GetSong(CdRip* r, DWORD index, CdRipSong* song)
{
    if (!r || !song) return E_INVALIDARG;
    Lock lock(r);
    if (index >= r->state.tracks) return E_INVALIDARG;
    song->status = (CdRipSongStatus)r->song[index];
    song->percent = song->status == CDRIP_SONG_DONE ? 100 : 0;
    if (song->status != CDRIP_SONG_WORKING) return S_OK;
    const DWORD number = r->audio.tracks[index].number;         // two are at work while the one before is finished
    if (number <= r->state.track) song->percent = number < r->state.track || r->percent > 99 ? 99 : r->percent;
    return S_OK;
}
static void Cancel(CdRip* r)
{
    if (!r) return;
    Lock lock(r);
    switch (r->state.status) {
    case CDRIP_RIPPING:
        r->cancel = true;
        SetEvent(r->stop);
        disc360_cd_extract_cancel(r->job);
        break;
    case CDRIP_READING_DISC: case CDRIP_LOOKING_UP: case CDRIP_CHOOSE_EDITION:
        r->cancel = true;
        disc360_cd_lookup_cancel(r->lookup);
        break;
    default: return;
    }
    SetEvent(r->wake);
}
static void Close(CdRip* r)
{
    if (!r) return;
    {
        Lock lock(r);
        r->quit = r->cancel = true;
        disc360_cd_extract_cancel(r->job);
        disc360_cd_lookup_cancel(r->lookup);
        SetEvent(r->stop);
        for (auto& f : r->fetch)
            if (f.thread) {
                SetEvent(f.stop);
                SetEvent(f.wake);
            }
    }
    SetEvent(r->wake);
    for (auto& f : r->fetch) if (f.thread) WaitForSingleObject(f.thread, INFINITE);
    WaitForSingleObject(r->thread, INFINITE);
#ifdef CDRIP_TIMING
    StacksMost();
#endif
    Free(r);
}

extern "C" BOOL CdRipOpen() { return g_open; }
extern "C" const CdRipApi* CdRipGetApi(DWORD version)
{
    static const CdRipApi api = { CDRIP_VERSION, sizeof(CdRipApi), Open, GetState, GetEdition, GetCover, ChooseEdition, GetAlbum, GetTrack,
        Start, Cancel, Close, CDRIP_AGAIN | CDRIP_MORE | CDRIP_GOES_ON, GetLargeCover, StartMore, GetSong };
    return version == CDRIP_VERSION ? &api : NULL;
}
