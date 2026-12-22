#include <xtl.h>

const char* FtpStart(char* ip);   // ip holds 16 chars; returns an error text or NULL
void FtpStop();
struct FtpXfer { char name[40]; bool store, done; ULONGLONG bytes, size; };    // size is 0 while unknown (uploads)
#define FTP_RECENT 4
int FtpRecent(FtpXfer* out);        // the latest transfers, newest first
int FtpClients();                   // clients connected right now
DWORD FtpBytes();                   // data moved so far (wraps)
void DashStartPatcher();
void NotifyLogStart();
void PackagesStart();
void PackagesReset();
void GuideStart();                      // the 9199 Guide (guide.cpp)
void LibraryScan();                     // looks for changes in HDD:\Music, in the background (library.cpp)
void LibraryReset();
void LibraryDatabaseChanged();
void MusicPace();
void MusicStart();                      // HDD:\Music in the music library (music.cpp)
bool PackageLaunch(const char* name);   // starts the game folder a PRISM_ package stands for
void LiveStatus(DWORD status);          // Live connection status, from the notify hook
extern "C" void LogNotify(DWORD id, DWORD param, DWORD caller);
