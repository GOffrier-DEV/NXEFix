// music.cpp: xam's player and our file types; library.cpp: HDD:\Music in the Hard Drive entry
#pragma once
#include <xtl.h>
int MusicType(const WCHAR* name);                           // by extension: 4 MP3 and ours, 8 WMA, others
int MusicInfo(const WCHAR* path, BYTE* song);               // fills xam's song record; path relative to HDD:\Music
int MusicOpen(const WCHAR* path, int type, void** stream);
void MusicScanLink();                                       // makes PrsmM: for the calling title
void XamPut(DWORD at, DWORD value);                         // writes a word of code or data in a system module
bool DashRunning();                                         // our 9199 dash is the title in memory

bool LibraryInstall();
int LibrarySavePlaylistSong(void* self, void* playlist, const DWORD* song);
