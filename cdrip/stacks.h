// build.py --timing only: how much of its stack each thread of cdrip.xex uses, the lines "CD stack" of HDD:\cdrip.log.
// A thread fills what is still free of its stack with a pattern when it starts and counts at its end what of it is left. The kernel (17559) has the
// bounds in the thread, which r13 + 100 points to: 5C the high end, 60 the low one (KeInitializeThread, KiSwapContext).
#pragma once
enum { STACK_FILL = 0x6B615374, STACK_GAP = 2048 };     // an interrupt puts 1792 bytes right below the stack pointer (KiCommonInterruptHandler)
void LogCdDiagnostic(const char* text, HRESULT status = S_OK);
static void Append(const char* text);           // a line to the log

#ifndef STACK_BOUNDS                            // a test has its own
#define STACK_BOUNDS OwnStack
static void OwnStack(BYTE** low, BYTE** high)
{
    BYTE* thread;
    __asm__("lwz %0, 0x100(13)" : "=b"(thread));
    *high = *(BYTE**)(thread + 0x5C);
    *low = *(BYTE**)(thread + 0x60);
}
#endif

static CRITICAL_SECTION g_stacks;               // also around the log: several threads end at the same time
static StackUse* g_live[24];
static StackUse* g_writer;                      // of the thread that writes to the log just now. That isn't to count as its use: counted before, filled again after
static struct { const char* name; DWORD size, most, threads; } g_kinds[12];     // all threads of one name together

// Of the calling thread. Writes nothing near the stack pointer. What is above the gap counts as used: up to 2 KB too much for a thread that never goes deep
__attribute__((noinline)) void StackUse::Fill()
{
    BYTE* const end = (BYTE*)__builtin_frame_address(0) - STACK_GAP;
    if (!low || end < low) return;
    top = (BYTE*)((ULONG_PTR)end & ~(ULONG_PTR)15);
    for (volatile DWORD* p = (volatile DWORD*)low; (BYTE*)p < top; p++) *p = STACK_FILL;
}
void StackUse::Count()                          // of any thread that is still there
{
    if (!low || this == g_writer) return;
    const BYTE* p = low;
    while (p < top && *(const volatile DWORD*)p == STACK_FILL) p += 4;
    if ((DWORD)(high - p) > most) most = (DWORD)(high - p);
}
static StackUse* Own()
{
    const BYTE* here = (BYTE*)__builtin_frame_address(0);
    for (StackUse* live : g_live) if (live && live->low && live->low <= here && here < live->high) return live;
    return NULL;
}
StackUse::StackUse(const char* thread) : name(thread), low(NULL), high(NULL), top(NULL), most(0)
{
    BYTE *from, *to, *const here = (BYTE*)__builtin_frame_address(0);
    EnterCriticalSection(&g_stacks);
    if (Own()) name = NULL;                     // called without a thread of its own: it is the caller's stack, whose line says it
    STACK_BOUNDS(&from, &to);
    if (name && from < here && here < to && to - from <= 1024 * 1024) { low = from; high = to; }
    Fill();
    for (StackUse*& live : g_live) if (name && !live) { live = this; break; }
    LeaveCriticalSection(&g_stacks);
}
StackUse::~StackUse()
{
    if (!name) return;
    EnterCriticalSection(&g_stacks);
    Count();
    for (StackUse*& live : g_live) if (live == this) live = NULL;
    for (auto& kind : g_kinds) {
        if (kind.name && strcmp(kind.name, name)) continue;
        kind.name = name;
        kind.size = (DWORD)(high - low);
        if (most > kind.most) kind.most = most;
        kind.threads++;
        break;
    }
    char line[160];
    if (low) sprintf_s(line, sizeof(line), "CD stack %s: %u bytes, %u used at most, %u left", name, (unsigned)(high - low), (unsigned)most, (unsigned)(high - low - most));
    else sprintf_s(line, sizeof(line), "CD stack %s: its bounds weren't found", name);
    LogCdDiagnostic(line);
    LeaveCriticalSection(&g_stacks);
}

static StackUse* BeginWriting()                 // NULL: it has begun already, or its stack isn't measured
{
    StackUse* own = g_writer ? NULL : Own();
    if (own) own->Count();
    if (own) g_writer = own;
    return own;
}
static void EndWriting(StackUse* own)
{
    if (!own) return;
    g_writer = NULL;
    own->Fill();
}

static void StacksNow()                         // the threads that are there, in one line: after each song
{
    char line[600];
    int n = sprintf_s(line, sizeof(line), "CD stack so far, KB used of all:");
    for (StackUse* live : g_live) {
        if (!live || !live->low || n > 520) continue;
        live->Count();
        n += sprintf_s(line + n, sizeof(line) - n, " %s %u.%u/%u", live->name, (unsigned)(live->most / 1024), (unsigned)(live->most % 1024 * 10 / 1024), (unsigned)((live->high - live->low) / 1024));
    }
    LogCdDiagnostic(line);
}
void LogCdDiagnostic(const char* text, HRESULT) // the lines this log is for: the times of a song, the drive's measurement, stacks
{
    const bool song = !strncmp(text, "CD rip track", 12);
    if (!song && strncmp(text, "CD drive", 8) && strncmp(text, "CD stack", 8)) return;
    EnterCriticalSection(&g_stacks);
    StackUse* own = BeginWriting();
    Append(text);
    if (song) StacksNow();
    EndWriting(own);
    LeaveCriticalSection(&g_stacks);
}
void StacksMost()                               // one line for each kind of thread, those that are there too: after a rip and at the end
{
    EnterCriticalSection(&g_stacks);
    StackUse* own = BeginWriting();
    LogCdDiagnostic("CD stack: the most of all threads until now");
    char line[160];
    for (StackUse* live : g_live) {
        if (!live || !live->low) continue;
        live->Count();
        bool known = false;
        for (auto& kind : g_kinds) known |= kind.name && !strcmp(kind.name, live->name) && kind.most >= live->most;
        if (known) continue;
        sprintf_s(line, sizeof(line), "CD stack   %-15s %6u bytes, %6u used, %6u left, still there", live->name, (unsigned)(live->high - live->low), (unsigned)live->most, (unsigned)(live->high - live->low - live->most));
        LogCdDiagnostic(line);
    }
    for (auto& kind : g_kinds) {
        if (!kind.name) break;
        sprintf_s(line, sizeof(line), "CD stack   %-15s %6u bytes, %6u used, %6u left, %u threads", kind.name, (unsigned)kind.size, (unsigned)kind.most, (unsigned)(kind.size - kind.most), (unsigned)kind.threads);
        LogCdDiagnostic(line);
    }
    EndWriting(own);
    LeaveCriticalSection(&g_stacks);
}
