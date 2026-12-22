// The few names of Microsoft's C library that lib360disc uses, for clang with picolibc. Included before every source.
// (RXDK has headers of its own for this, under the GPL 3. They aren't used here.)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <wctype.h>
#include <errno.h>
#ifdef __cplusplus
#undef offsetof
#define offsetof(s, m) __builtin_offsetof(s, m)
#endif
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
#define _MAX_PATH 260
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#undef __fallthrough
#define __fallthrough
#define __noop ((void)0)
#define __try if (0)
#define __except(e) else
#define __finally
