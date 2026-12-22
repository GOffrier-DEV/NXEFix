// Titles and durations of WAV, FLAC and Opus files
#pragma once
#include "codec/mc.h"
typedef unsigned short U16;
struct Tags {
    U16 title[40], artist[40], album[40], albumArtist[40], genre[40];
    unsigned track, disc, ms;               // 0: not there
};
// the file is at its start; false when it isn't one of the three. Fields it doesn't have stay empty.
bool ReadTags(const McIo* io, Tags& t);

struct Wav {
    unsigned rate, channels, bits, frame;   // frame: bytes for all channels, 0 = no format yet
    bool isFloat;
    unsigned dataPos, dataSize, left;       // dataSize 0xFFFFFFFF: to the end of the file
};
bool ParseWav(const McIo* io, Wav& w, Tags* t);     // leaves the file at the first sample; t: LIST and ID3 chunks before it
