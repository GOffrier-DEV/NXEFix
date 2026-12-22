// What the FFmpeg objects need from a C library, on top of libcmt. Memory comes from xam's allocator, with the
// attributes its own codecs use: the plugin has no heap.
#include <math.h>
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
#undef cosf
#undef sinf
float cosf_(float x) { return (float)cos(x); }
float sinf_(float x) { return (float)sin(x); }
double exp2(double x) { return pow(2.0, x); }
float exp2f(float x) { return (float)pow(2.0, (double)x); }
int __fpclassifyf(float f) { unsigned u = *(unsigned*)&f & 0x7fffffff; return u > 0x7f800000 ? 0 : u == 0x7f800000 ? 1 : u == 0 ? 2 : u < 0x800000 ? 3 : 4; }
}
#pragma comment(linker, "/ALTERNATENAME:cosf=cosf_ /ALTERNATENAME:sinf=sinf_")
