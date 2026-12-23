// Other texts in the tags of a FLAC or an MP3 (tagedit.cpp)
#pragma once
typedef unsigned short U16;
enum { EDIT_NO, EDIT_DONE, EDIT_MORE };     // NO: another format, something unusual, or no room. b may be changed nevertheless
// b: the first n bytes of the file; MORE: they aren't enough. text: title, performer, album, album's artist, genre; set: a bit for each that
// is to be written, none of them empty. from, to: the bytes of the file that are other now
int EditTags(unsigned char* b, unsigned n, const U16 (*text)[40], int set, unsigned* from, unsigned* to);
