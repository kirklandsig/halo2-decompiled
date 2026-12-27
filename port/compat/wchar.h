/* Declares the game's 16-bit string, character and print functions.
   On ELF hosts the port supplies these because the host C library
   uses 32-bit wide characters. */

#ifndef PORT_WCHAR_H
#define PORT_WCHAR_H

#include "port_crt.h"

/* A wide character as the character tests take it and towlower returns it:
   16 bits, as on the console. */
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

/* wide characters (on ELF, iswalnum also accepts the keyboard's accented letters) */
wint_t __cdecl towlower(wint_t character) PORT_WIDE(towlower);
int __cdecl iswspace(wint_t character) PORT_WIDE(iswspace);
int __cdecl iswalnum(wint_t character) PORT_WIDE(iswalnum);

/* The port's runtime supplies these Microsoft functions. */
int __cdecl _wcsicmp(const wchar_t *a, const wchar_t *b);

/* Write at most count wide characters and append a zero only if there is room.
   Return the character count excluding the terminator, or -1 if the text exceeds count. */
int __cdecl _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments);

PORT_EXTERN_C_END

#endif /* PORT_WCHAR_H */
