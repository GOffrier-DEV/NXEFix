// Between the plugin (cdrip.cpp, always in memory) and ripcd.xex (ripcd.cpp), which goes into the dash's memory when Rip CD is chosen.
#pragma once
#include <xtl.h>
#define RIPCD_VERSION 1
#define NAME 40                             // characters of a name in xam and in the dash
struct Names { DWORD disc, tracks; WCHAR album[NAME], artist[NAME]; struct { WCHAR title[NAME], artist[NAME]; } track[1]; };
struct RipHost {
    DWORD version;
    void* (*Alloc)(size_t);                 // on a thread of the dash its memory
    void (*Free)(void*);
    bool (*Post)(const Names*);             // names for xam (cdinfo.cpp), copied
    bool (*Pending)();                      // xam hasn't come for them yet
    void (*Put)(DWORD at, DWORD value);     // writes a word of code or data
    void (*Scan)();                         // LibraryScan
    void (*Link)();                         // MusicScanLink
    void (*Log)(DWORD id, DWORD param, DWORD caller);
    DWORD Thunk[3];                         // functions the dash's code can branch to: they go on to the last three below
};
struct RipPages {
    int (*Select)(DWORD* page, DWORD* message);
    int (*Worker)(DWORD* worker, BYTE* disc);
    int (*Progress)(DWORD* page);
    int (*Drop)(DWORD* worker);
};
typedef const RipPages* (*RipPagesFn)(const RipHost*);      // ordinal 1. NULL: the dash isn't as expected
// ---- xam 17559: its CD source ----
#define CD            ((DWORD*)0x81AEC6E0)
#define CD_VT         0x81619880
#define DISC          (*(volatile DWORD*)0x81AECF1C)                 // counts disc changes
// ---- dash.xex 9199 ----
#define SELECT_AT     0x9201BB30            // the message function in the table of RipCDSelectScene
#define SELECT_WAS    0x92236FC8
#define StockSelect   ((int (*)(DWORD*, DWORD*))SELECT_WAS)
