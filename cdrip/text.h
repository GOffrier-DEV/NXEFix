// Numbers to text and back, in place of a C library's: picolibc's brings its files and streams, libcmt's its locales.
#pragma once
#include <stdarg.h>
#include <string.h>

// What sprintf_s and FFmpeg format: whole numbers, characters and strings. (picolibc's own brings its files and streams.)
static int Format(char* to, size_t room, const char* f, va_list args)
{
    size_t n = 0;
    auto put = [&](char c) { if (n + 1 < room) to[n] = c; n++; };
    for (; *f; f++) {
        if (*f != '%') { put(*f); continue; }
        bool left = false, zero = false, other = false;
        for (f++; *f == '-' || *f == '0' || *f == '#' || *f == '+' || *f == ' '; f++) {
            if (*f == '-') left = true; else if (*f == '0') zero = true; else other = *f == '#';
        }
        int width = 0, precision = -1, wide = 0;
        if (*f == '*') { width = va_arg(args, int); f++; } else while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
        if (*f == '.') {
            precision = 0;
            if (*++f == '*') { precision = va_arg(args, int); f++; } else while (*f >= '0' && *f <= '9') precision = precision * 10 + *f++ - '0';
        }
        if (!strncmp(f, "I64", 3)) { wide = 2; f += 3; }
        for (; *f == 'l' || *f == 'h' || *f == 'z' || *f == 'j' || *f == 't'; f++) wide += *f == 'l' ? 1 : *f == 'j' ? 2 : 0;
        char digits[24], sign = 0;
        const char* text = digits;
        int length = 0;
        if (*f == 's') {
            text = va_arg(args, const char*);
            if (!text) text = "(null)";
            while ((precision < 0 || length < precision) && text[length]) length++;
            precision = -1;
        } else if (*f == 'c') { digits[0] = (char)va_arg(args, int); length = 1; }
        else if (*f == 'd' || *f == 'i' || *f == 'u' || *f == 'x' || *f == 'X' || *f == 'p') {
            const bool isSigned = *f == 'd' || *f == 'i';
            unsigned long long v = wide > 1 ? va_arg(args, unsigned long long) : isSigned ? (unsigned long long)(long long)va_arg(args, int) : va_arg(args, unsigned);
            if (isSigned && (long long)v < 0) { sign = '-'; v = 0 - v; }
            const unsigned base = isSigned || *f == 'u' ? 10 : 16;
            char* p = digits + sizeof(digits);
            for (; v; v /= base) *--p = "0123456789abcdef"[v % base] - (*f == 'X' && v % base > 9 ? 32 : 0);
            text = p;
            length = int(digits + sizeof(digits) - p);
            if (precision < 0) precision = 1; else zero = false;
            if (other && base == 16) { put('0'); put('x'); width -= 2; }
        } else if (*f == 'e' || *f == 'f' || *f == 'g') { (void)va_arg(args, double); digits[0] = '?'; length = 1; }   // no text of ours has one
        else { if (*f) put(*f); else f--; continue; }
        const int zeros = precision > length ? precision - length : 0;
        int pad = width - length - zeros - (sign != 0);
        if (!left && !zero) for (; pad > 0; pad--) put(' ');
        if (sign) put(sign);
        if (!left && zero) for (; pad > 0; pad--) put('0');
        for (int i = 0; i < zeros; i++) put('0');
        for (int i = 0; i < length; i++) put(text[i]);
        for (; pad > 0; pad--) put(' ');
    }
    if (room) to[n < room ? n : room - 1] = 0;
    return (int)n;
}

// Decimal numbers, exact for whole ones: the defaults of FFmpeg's encoders ("b", "0") go through this
static double ToDouble(const char* text, const char** end)
{
    const char* p = text;
    while (*p == ' ' || (*p >= 9 && *p <= 13)) p++;
    const bool minus = *p == '-';
    if (*p == '-' || *p == '+') p++;
    double v = 0, scale = 1;
    int digits = 0;
    for (; *p >= '0' && *p <= '9'; p++, digits++) v = v * 10 + (*p - '0');
    if (*p == '.') for (p++; *p >= '0' && *p <= '9'; p++, digits++) { v = v * 10 + (*p - '0'); scale *= 10; }
    if (!digits) { if (end) *end = text; return 0; }
    if (*p == 'e' || *p == 'E') {
        const char* q = p + 1;
        const bool down = *q == '-';
        if (*q == '-' || *q == '+') q++;
        if (*q >= '0' && *q <= '9') {
            int e = 0;
            for (; *q >= '0' && *q <= '9'; q++) if (e < 400) e = e * 10 + *q - '0';
            for (; e; e--) if (down) scale *= 10; else v *= 10;
            p = q;
        }
    }
    if (end) *end = p;
    v /= scale;
    return minus ? -v : v;
}
