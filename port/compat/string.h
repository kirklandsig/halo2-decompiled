/* port/compat/string.h: the host's <string.h>, plus what the game reaches
   through Microsoft's <string.h>: the wide-character string calls such as
   wcsncpy (the host keeps them in <wchar.h>) and the case-blind compares
   _wcsicmp and _strnicmp (0 for equal text). The port's runtime defines the
   two Microsoft names. */

#ifndef PORT_STRING_H
#define PORT_STRING_H

/* Microsoft's C library gives C++ the C prototypes of strchr, strrchr,
   strstr, strpbrk and memchr: one function each, returning a plain pointer
   into a const string, which the game returns as char *. The host's C
   library gives C++ a const-correct pair instead, but only for a compiler it
   recognises by its version test; with clang that test is hidden for this
   one header so the C prototypes are used. GCC accepts the game's form with
   -fpermissive. */
#if defined(__clang__) && defined(__cplusplus) && __has_include(<features.h>)
#include <features.h>
#pragma push_macro("__glibc_clang_prereq")
#undef __glibc_clang_prereq
#define __glibc_clang_prereq(major, minor) 0
#include_next <string.h>
#pragma pop_macro("__glibc_clang_prereq")
#else
#include_next <string.h>
#endif
#include <wchar.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
int _wcsicmp(const wchar_t *a, const wchar_t *b);
int _strnicmp(const char *a, const char *b, size_t count);
#ifdef __cplusplus
}
#endif

#endif /* PORT_STRING_H */
