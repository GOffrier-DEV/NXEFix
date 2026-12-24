#include <xtl.h>
#include "barrier.h"

const char* FtpStart(char* ip);   // ip holds 16 chars; returns an error text or NULL
void FtpStop();
bool FtpMoved(const char* ip);      // the console has got another address than this one: start again
struct FtpXfer { char name[43]; bool store; volatile bool live, done; LONG number; ULONGLONG bytes, size; };    // size is 0 while unknown (uploads)
#define FTP_RECENT 4
int FtpRecent(FtpXfer* out);        // the transfers that run, then the latest that are done, newest first
int FtpClients();                   // clients connected right now
DWORD FtpGone();                    // counts files and folders that were deleted or renamed
DWORD FtpBytes();                   // data moved so far (wraps)
void DashStartPatcher();
void NotifyLogStart();
void PackagesBegin();                   // starts music and Guide; PackagesStart also waits for the index of the games, 3 s at most
void PackagesStart();
void PackagesReset();
void GuideStart();                      // the 9199 Guide (guide.cpp)
void GuideTick();                       // its files ready while the dash runs
bool GuideDashFull(char* to);            // where the 9199 dash is, if it has been up (pages/games.inl)
bool GuideDiscOrder(DWORD media, char* full);       // the order for a new 9199 dash to play the CD (7) or film (5); full: its path, 1020 characters
void GuideDashPath();                   // the 9199 dash is up: the Guide keeps where it is (pages/games.inl)
void LibraryScan();                     // looks for changes in HDD:\Music, in the background (library.cpp)
void LibraryReset();
void LibraryDatabaseChanged();
void MusicPace();
void MusicStart();                      // HDD:\Music in the music library (music.cpp)
void CdRipDash();                       // the names of a CD (cdinfo.cpp) and Rip CD (cdrip.cpp): a new dash is in memory
bool PackageLaunch(const char* name, DWORD flags = 0);      // starts the game folder a PRISM_ package stands for
void LiveStatus(DWORD status);          // Live connection status, from the notify hook
struct XamHook { DWORD at, original; void* to; };
#define MAKE_CALL 1                     // added to at: a call in place of an instruction that isn't one
void XamJump(DWORD at, const void* to);  // writes "jump to" there, 16 bytes
void PatchJump(DWORD* f, const void* to);    // the same over code that runs already, in one cache line
bool XamHooks(const XamHook* hooks, int count, DWORD stubs);     // into xam, all or none (nxefix.cpp)
typedef int (*Reader)(void*, void*);
int Guarded(Reader read, void* a, void* b);     // what read returns; 0: it crashed on what it read (nxefix.cpp)
extern "C" void LogNotify(DWORD id, DWORD param, DWORD caller);
