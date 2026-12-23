// music.cpp: xam's player and our file types; library.cpp: HDD:\Music in the Hard Drive entry
#pragma once
#include <xtl.h>
// Delete in the dash deletes files of HDD:\Music, after its own question, and Edit Info changes their names. Without this line both do nothing to them
#define DELETE_FILES
int MusicType(const WCHAR* name);                           // by extension: 4 MP3 and ours, 8 WMA, others
int MusicInfo(const WCHAR* path, BYTE* song);               // fills xam's song record; path relative to HDD:\Music
struct TagFile { HANDLE h; DWORD pos, at, have, chunk; BYTE buf[16384]; };
DWORD MusicTags(const char* file, const WCHAR* path, TagFile& f, BYTE* song);  // the same for a scan; file: as the title opens it. The disc's number, or
#define NOFILE 0xFFFFFFFF                                    // it can't be opened: the title is its name
int MusicOpen(const WCHAR* path, int type, void** stream);
void MusicScanLink();                                       // makes PrsmM: for the calling title
void XamPut(DWORD at, DWORD value);                         // writes a word of code or data in a system module
extern volatile bool g_musicDeleted;                        // the library is to be looked through again
bool DashRunning();                                         // our 9199 dash is the title in memory

bool LibraryInstall();
int LibrarySavePlaylistSong(void* self, void* playlist, const DWORD* song);
int LibraryDeleteSong(const DWORD* item);
int LibraryDeleteGroup(const DWORD* item);
int LibraryEditSong(const DWORD* edit);
int LibraryEditAlbum(const DWORD* edit);
