// What the FFmpeg objects need from a C library, on top of libcmt. Memory comes from xam's allocator, with the
// attributes its own codecs use: the plugin has no heap.
// libcmt's own versions of the functions from sincos() on bring its locales, signals, math errors and xapilib's heap: 13 KB.
#include <string.h>
#pragma function(memcpy, memset)
#define ATTR 0x208C8014
extern "C" {
void* __cdecl malloc(size_t n)
{
    if (n > 0x4000000) return 0;
    char* p = ((char* (*)(size_t, unsigned long))0x816E69E0)(n + 16, ATTR);
    if (!p) return 0;
    *(size_t*)p = n;
    return p + 16;
}
void __cdecl free(void* p) { if (p) ((void (*)(void*, unsigned long))0x816E6AB0)((char*)p - 16, ATTR); }
void* __cdecl calloc(size_t a, size_t b)
{
    if (b && a > 0x4000000 / b) return 0;
    void* p = malloc(a * b);
    if (p) memset(p, 0, a * b);
    return p;
}
void* __cdecl realloc(void* q, size_t n)
{
    void* p = malloc(n);
    if (p && q) {
        size_t o = *(size_t*)((char*)q - 16);
        memcpy(p, q, o < n ? o : n);
        free(q);
    }
    return p;
}
static double sincos(double x, int quarter)        // sin(x + quarter * pi/2); the decoders' tables need a few turns at most
{
    int n = (int)(x * 0.63661977236758134 + (x < 0 ? -0.5 : 0.5));
    x = (x - n * 1.5707963267948966) - n * 6.123233995736766e-17;
    n += quarter;
    double s = 1, t = 1, q = -x * x;
    int i = 2;
    if (n & 1) i = 1; else s = t = x;
    for (; i < 20; i += 2) s += t = t * q / (i * (i + 1));
    return n & 2 ? -s : s;
}
float cosf_(float x) { return (float)sincos(x, 1); }
float sinf_(float x) { return (float)sincos(x, 0); }
double exp2(double x)
{
    if (x < -1000) return 0;
    if (x > 1000) x = 1000;
    int n = (int)(x + (x < 0 ? -0.5 : 0.5));
    double s = 1, t = 1, y = (x - n) * 0.69314718055994531;
    for (int i = 1; i < 16; i++) s += t = t * y / i;
    for (; n > 0; n--) s *= 2;
    for (; n < 0; n++) s *= 0.5;
    return s;
}
float exp2f(float x) { return (float)exp2(x); }
void __cdecl abort() { for (;;) __asm { twi 31, r0, 22 } }     // a check in the decoder: never false
static int Lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int __cdecl _strnicmp(const char* a, const char* b, size_t n)
{
    for (; n; n--, a++, b++) {
        int d = Lower((unsigned char)*a) - Lower((unsigned char)*b);
        if (d || !*a) return d;
    }
    return 0;
}
int __cdecl _stricmp(const char* a, const char* b) { return _strnicmp(a, b, 0x7FFFFFFF); }
int __cdecl _wcsicmp(const wchar_t* a, const wchar_t* b)       // for xapilib's lstrcmpiW, which nothing calls
{
    while (*a && Lower(*a) == Lower(*b)) a++, b++;
    return Lower(*a) - Lower(*b);
}
wchar_t* __stdcall lstrcpynW(wchar_t* to, const wchar_t* from, int room)
{
    wchar_t* p = to;
    if (room > 0) {
        while (--room && *from) *p++ = *from++;
        *p = 0;
    }
    return to;
}
int __fpclassifyf(float f) { unsigned u = *(unsigned*)&f & 0x7fffffff; return u > 0x7f800000 ? 0 : u == 0x7f800000 ? 1 : u == 0 ? 2 : u < 0x800000 ? 3 : 4; }
}
// The bit allocation is shared by FFmpeg's Opus encoder and decoder. These are the encoder's part of it, 1.7 KB, called only when it encodes: the
// linker takes the first of each name, and elf2coff.py marks FFmpeg's as replaceable
extern "C" {
__declspec(noinline) inline void ff_opus_rc_enc_cdf() {}
__declspec(noinline) inline void ff_opus_rc_enc_log() {}
__declspec(noinline) inline void ff_opus_rc_enc_uint() {}
void NoEncoder() { ff_opus_rc_enc_cdf(); ff_opus_rc_enc_log(); ff_opus_rc_enc_uint(); }     // or the compiler leaves them out. Not linked
}
#pragma comment(linker, "/ALTERNATENAME:cosf=cosf_ /ALTERNATENAME:sinf=sinf_")
