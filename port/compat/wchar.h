/* port/compat/wchar.h: the wide (16-bit) text calls the game makes, each
   __cdecl: the wide string calls, the wide character tests the game reaches
   through the console's <wchar.h> (towlower, iswspace, iswalnum), wide
   formatted print under Microsoft's name (_vsnwprintf) and the case-blind
   wide compare (_wcsicmp, 0 for equal text). On an ELF host every one of
   them goes to the port's 16-bit runtime (see port_crt.h). */

#ifndef PORT_WCHAR_H
#define PORT_WCHAR_H

#include "port_crt.h"

/* A wide character as the character tests take and return it: 16 bits, as
   on the console. */
typedef unsigned short wint_t;

PORT_EXTERN_C_BEGIN

/* wide strings */
size_t __cdecl wcslen(const wchar_t *text) PORT_WIDE(wcslen);
wchar_t *__cdecl wcsncpy(wchar_t *destination, const wchar_t *source, size_t count) PORT_WIDE(wcsncpy);
wchar_t *__cdecl wcsncat(wchar_t *destination, const wchar_t *source, size_t count) PORT_WIDE(wcsncat);
int __cdecl wcscmp(const wchar_t *a, const wchar_t *b) PORT_WIDE(wcscmp);
int __cdecl wcsncmp(const wchar_t *a, const wchar_t *b, size_t count) PORT_WIDE(wcsncmp);
/* one function, returning a plain pointer into a const string, as in C */
wchar_t *__cdecl wcschr(const wchar_t *text, wchar_t character) PORT_WIDE(wcschr);

/* wide characters (the C locale's rules: the port never changes locale) */
wint_t __cdecl towlower(wint_t character) PORT_WIDE(towlower);
int __cdecl iswspace(wint_t character) PORT_WIDE(iswspace);
int __cdecl iswalnum(wint_t character) PORT_WIDE(iswalnum);

/* Microsoft's names, which the port's runtime defines. _vsnwprintf writes
   at most count characters and, as the game's own comment on it says, does
   not end the text with a zero when it fills the buffer. */
int __cdecl _wcsicmp(const wchar_t *a, const wchar_t *b);
int __cdecl _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments);

PORT_EXTERN_C_END

#endif /* PORT_WCHAR_H */
