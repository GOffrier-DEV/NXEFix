// cdrip.xex: ripping an audio CD with lib360disc. Loaded by NXEfix only while the dash shows the CD or rips it; in the dash's (title's) memory.
// One export (ordinal 1): const CdRipApi* CdRipGetApi(DWORD version). Host calls come from one thread at a time. Nothing here blocks longer
// than a frame except Close, which cancels and joins. Text is UTF-8 unless WCHAR.
#pragma once
#include <xtl.h>
#define CDRIP_VERSION 2
enum CdRipFormat { CDRIP_WAV, CDRIP_FLAC, CDRIP_OPUS };
enum CdRipStatus { CDRIP_READING_DISC, CDRIP_LOOKING_UP, CDRIP_CHOOSE_EDITION, CDRIP_READY, CDRIP_RIPPING, CDRIP_DONE, CDRIP_CANCELLED, CDRIP_FAILED };
enum CdRipLookup { CDRIP_NONE, CDRIP_FOUND, CDRIP_NO_MATCH, CDRIP_OFFLINE };
#define CDRIP_AGAIN 1      // ChooseEdition works in every state before Start: -1 ends a lookup that still runs, another can be chosen after one
#define CDRIP_MORE 2       // StartMore is there
#define CDRIP_GOES_ON 4    // GetSong is there, and a song that can't be read doesn't end the rip: as in 9199 it has failed and the next one comes
struct CdRipEdition { WCHAR title[128], artist[128]; WCHAR line[128]; };     // line: year, country, label, catalogue number, format; what tells editions apart
struct CdRipTrack { WCHAR title[128], artist[128]; DWORD seconds; };
struct CdRipState {
    CdRipStatus status; CdRipLookup lookup; HRESULT error;          // error with CDRIP_READY: ERROR_TIME_SKEW when OFFLINE is the console's date, not the network
    DWORD editions, tracks;
    DWORD track, trackPercent, discPercent, done, total;    // while ripping: track is the number on the disc
    DWORD verified;                                         // tracks AccurateRip agrees with
};
enum CdRipSongStatus { CDRIP_SONG_WAITING, CDRIP_SONG_WORKING, CDRIP_SONG_DONE, CDRIP_SONG_FAILED };       // the numbers of 9199's page
struct CdRipSong { CdRipSongStatus status; DWORD percent; };
struct CdRip;
struct CdRipApi {
    DWORD version, size;
    HRESULT (*Open)(CdRip** rip);                                              // reads the disc, then looks it up, both in the background
    HRESULT (*GetState)(CdRip*, CdRipState*);
    HRESULT (*GetEdition)(CdRip*, DWORD index, CdRipEdition*);
    HRESULT (*GetCover)(CdRip*, DWORD index, void* data, DWORD room, DWORD* size);     // small front cover of an edition; E_PENDING while it loads, S_FALSE none
    HRESULT (*ChooseEdition)(CdRip*, LONG index);                              // -1: none of them
    HRESULT (*GetAlbum)(CdRip*, CdRipEdition*);                                // the chosen one, S_FALSE without
    HRESULT (*GetTrack)(CdRip*, DWORD index, CdRipTrack*);                     // in the order of the disc
    HRESULT (*Start)(CdRip*, const char* root, CdRipFormat, ULONGLONG trackMask);      // root e.g. PrsmM:\Music : <root>\Artist\Album\NN Title.ext
    void (*Cancel)(CdRip*);                                                    // finished tracks stay, the one being written goes
    void (*Close)(CdRip*);
    // version 2
    DWORD flags;                                                               // CDRIP_AGAIN, CDRIP_MORE, CDRIP_GOES_ON
    HRESULT (*GetLargeCover)(CdRip*, DWORD index, void* data, DWORD room, DWORD* size);     // as GetCover, 500 pixels wide at most. Only the
                                                                               // edition asked for last is fetched; another index gives up the one before
    // with CDRIP_MORE
    HRESULT (*StartMore)(CdRip*, const char* root, CdRipFormat, ULONGLONG trackMask, ULONGLONG behind);     // behind: the songs 65 to 128
    // with CDRIP_GOES_ON
    HRESULT (*GetSong)(CdRip*, DWORD index, CdRipSong*);                       // in the order of the disc, since the last Start. CDRIP_DONE comes
                                                                               // also when songs have failed; done counts the others
};
