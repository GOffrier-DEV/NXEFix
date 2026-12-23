// What a module in the dash needs around cdrip.cpp: the entry point, a heap of its own that goes with it, and
// what the C++ parts ask of a runtime. No thread local storage and no constructors that would have to be run.
#include <xtl.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <string>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include "text.h"

static HANDLE g_heap;
static void* volatile g_reserve;       // for the small strings of C++, which can't say that there is no memory
enum { RESERVE = 64 * 1024 };
extern "C" BOOL CdRipOpen();
#ifdef CDRIP_TIMING
#include "stacks.h"
#endif

extern "C" BOOL WINAPI CdRipMain(HANDLE, DWORD reason, void*)
{
    if (reason == DLL_PROCESS_ATTACH) {
#ifdef CDRIP_TIMING
        InitializeCriticalSection(&g_stacks);
#endif
        g_heap = HeapCreate(0, 0, 0);
        if (g_heap) g_reserve = HeapAlloc(g_heap, 0, RESERVE);
        return g_heap != NULL;
    }
    // Still ripping: the dash itself is ending, its threads were stopped anywhere and its memory goes as a whole
    if (reason == DLL_PROCESS_DETACH && g_heap && !CdRipOpen()) {
        HeapDestroy(g_heap);
        g_heap = NULL;
    }
    return TRUE;
}

extern "C" {
void* malloc(size_t n) { return HeapAlloc(g_heap, 0, n); }                      // 16 byte alignment
void* calloc(size_t a, size_t b) { return b && a > (size_t)-1 / b ? NULL : HeapAlloc(g_heap, HEAP_ZERO_MEMORY, a * b); }
void free(void* p) { if (p) HeapFree(g_heap, 0, p); }
void* realloc(void* p, size_t n) { return p ? HeapReAlloc(g_heap, 0, p, n) : malloc(n); }
void* memalign(size_t, size_t n) { return malloc(n); }                          // FFmpeg's scalar code asks for 16
int posix_memalign(void** p, size_t, size_t n) { return (*p = malloc(n)) ? 0 : 12; }
[[noreturn]] void abort() { for (;;) __builtin_trap(); }
int __cxa_atexit(void (*)(void*), void*, void*) { return 0; }
void __cxa_pure_virtual() { abort(); }
}
void* operator new(size_t n)            // what can be large asks malloc itself and gives up without it
{
    void* p = malloc(n);
    if (p) {
        if (!g_reserve) {                                       // used up: there may be memory for the next time again
            void* again = malloc(RESERVE);
            if (InterlockedCompareExchangePointer(&g_reserve, again, NULL)) free(again);
        }
        return p;
    }
    for (int i = 0; i < 500; i++) {                             // another thread may be about to give memory back, or the reserve
        free(InterlockedExchangePointer(&g_reserve, NULL));
        if ((p = malloc(n)) != NULL) return p;
        Sleep(10);
    }
    abort();
}
void* operator new[](size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }

// ---- instead of the parts of a C library that want an operating system ----
extern "C" {
int* __rxdk_errno() { static int error; return &error; }                        // <errno.h>; nobody here reads it across threads
char* getenv(const char*) { return NULL; }

// FFmpeg looks for /dev/urandom or measures clocks
int av_random_bytes(uint8_t* p, size_t n) { return XNetRandom(p, (UINT)n) ? -1 : 0; }
uint32_t av_get_random_seed() { uint32_t v = GetTickCount(); av_random_bytes((uint8_t*)&v, 4); return v; }   // serial numbers of Ogg streams
// FFmpeg's messages: not wanted
void av_log(void*, int, const char*, ...) {}
void av_log_once(void*, int, int, int*, const char*, ...) {}
void av_vlog(void*, int, const char*, void*) {}
int av_log_get_level() { return -8; }
const char* av_default_item_name(void*) { return ""; }
}
namespace std { inline namespace _LIBCPP_ABI_NAMESPACE {
[[noreturn]] void __libcpp_verbose_abort(const char*, ...) noexcept { abort(); }
} }
template class std::basic_string<char>;

extern "C" {
float expf(float x) { return (float)exp(x); }
float log2f(float x) { return (float)(log(x) * 1.4426950408889634); }
float logf(float x) { return (float)log(x); }
}
extern "C" {
int vsnprintf(char* to, size_t n, const char* format, va_list args) { return Format(to, n, format, args); }
double strtod(const char* text, char** end) { return ToDouble(text, (const char**)end); }
int snprintf(char* to, size_t n, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(to, n, format, args);
    va_end(args);
    return length;
}
int sprintf_s(char* to, size_t n, const char* format, ...)      // too long: cut off, never written past the end
{
    va_list args;
    va_start(args, format);
    const int length = Format(to, n, format, args);
    va_end(args);
    return length;
}
// FFmpeg's parsers of times and sizes in option strings refer to these. No option here is one, so they are never called (the tests stop when they are);
// picolibc's would bring its streams and time zones.
int sscanf(const char*, const char*, ...) { return 0; }
size_t strftime(char* to, size_t n, const char*, const struct tm*) { if (n) *to = 0; return 0; }
time_t mktime(struct tm*) { return (time_t)-1; }
struct tm* gmtime_r(const time_t*, struct tm*) { return NULL; }
struct tm* localtime_r(const time_t*, struct tm*) { return NULL; }
}

#ifdef CDRIP_TIMING                             // build.py --timing: a log, for a test. LogCdDiagnostic() of stacks.h is the only one that calls this
static void Append(const char* text)
{
    HANDLE file = CreateFileA("PrsmM:\\cdrip.log", GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written;
    SetFilePointer(file, 0, NULL, FILE_END);
    WriteFile(file, text, (DWORD)strlen(text), &written, NULL);
    WriteFile(file, "\r\n", 2, &written, NULL);
    CloseHandle(file);
}
#endif
