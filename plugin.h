#include <xtl.h>

const char* FtpStart(char* ip);   // ip holds 16 chars; returns an error text or NULL
void FtpStop();
DWORD FtpBytes();                   // data moved so far (wraps)
void DashStartPatcher();

// Folder games in the dash's Game Library (games.cpp). The hooks replace calls inside dash.xex 9199.
void GamesReset();
void GamesLockHook(BYTE* lock);
DWORD GamesMetaDataHook(const BYTE* rec, BYTE* meta, void* overlapped);
DWORD GamesLaunchHook(const BYTE* rec, const char* image);
void GamesRefreshHook(BYTE* cache);
DWORD GamesAttributesHook(const BYTE* rec, BYTE* attributes, void* overlapped);
