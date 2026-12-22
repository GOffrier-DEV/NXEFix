// How much memory is left, kept for reading afterwards (the log of notifylog.cpp has other things in it by the time a game runs).
// Everything the Guide and the pages use belongs to the system and is the same memory in the dash and in a game:
// - programs, textures, glyphs, frame: pages of the system's pool (xam 816E5AA8 asks the kernel for pool 2, never the title's)
// - xam's heaps 1 to 8: fixed sizes, committed when xam starts (816E6618). 4 is all of XUI (3264 KB), 1 is xam's own (1984 KB)
extern "C" {
    void* MmAllocatePhysicalMemoryEx(DWORD pool, DWORD size, DWORD protect, DWORD from, DWORD to, DWORD align);
    void MmFreePhysicalMemory(DWORD pool, void* p);
}
struct MemoryNote {
    DWORD tick, when, page;                 // GetTickCount, the log's id, which page (its place in kPages), or why it was refused
    DWORD pool, title;                      // free pages of 4 KB
    DWORD xui, xuiLargest, xam, xamLargest; // heaps 4 and 1: free bytes, largest free block
};
#define NOTES 32
static struct {
    char mark[8];                           // to find it over XBDM
    volatile DWORD inGames;                 // the switch, see pages/games.inl
    DWORD count, page;
    MemoryNote note[NOTES];                 // the latest ones, in a ring
} g_memory = { "NXEMEM1" };

// RtlCreateHeap 8171F060: +30 free units of 16 bytes; +180 list of the free blocks from 2 KB up, smallest first (8171E18C)
static DWORD HeapFree(int number, DWORD* largest)
{
    BYTE* heap = *(BYTE**)(0x81AABFF8 + 24 * number + 4);
    *largest = 0;
    if (!heap) return 0;
    BYTE* last = *(BYTE**)(heap + 0x184);
    if (last != heap + 0x180) *largest = *(WORD*)(last - 8) * 16;
    return *(DWORD*)(heap + 0x30) * 16;
}
static const MemoryNote& Note(DWORD when, DWORD page)
{
    DWORD s[26] = { sizeof(s) };
    MmQueryStatistics(s);
    MemoryNote& n = g_memory.note[(InterlockedIncrement((LONG*)&g_memory.count) - 1) % NOTES];
    n.tick = GetTickCount();
    n.when = when;
    n.page = page;
    n.title = s[3];
    n.pool = s[14];
    n.xui = HeapFree(4, &n.xuiLargest);
    n.xam = HeapFree(1, &n.xamLargest);
    return n;
}
static void Memory(DWORD when)              // logged: free pages of the title, of the system
{
    const MemoryNote& n = Note(when, g_memory.page);
    LogNotify(when, n.title, n.pool);
}
