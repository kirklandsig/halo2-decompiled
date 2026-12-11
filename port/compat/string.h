/* port/compat/string.h: the memory and string calls the game makes, each
   __cdecl (see port_crt.h for why the port declares the C library itself).
   Like the console's <string.h>, it also gives the wide string calls
   (wcsncpy and kin, from wchar.h): several game files include only this
   header and copy 16-bit text. */

#ifndef PORT_STRING_H
#define PORT_STRING_H

#include "port_crt.h"
#include "wchar.h"

PORT_EXTERN_C_BEGIN

/* memory blocks */
void *__cdecl memset(void *destination, int value, size_t count);
void *__cdecl memcpy(void *destination, const void *source, size_t count);
void *__cdecl memmove(void *destination, const void *source, size_t count);
int __cdecl memcmp(const void *a, const void *b, size_t count);

/* text */
size_t __cdecl strlen(const char *text);
char *__cdecl strcpy(char *destination, const char *source);
char *__cdecl strncpy(char *destination, const char *source, size_t count);
int __cdecl strcmp(const char *a, const char *b);
int __cdecl strncmp(const char *a, const char *b, size_t count);
size_t __cdecl strspn(const char *text, const char *accept);

/* Searches. One function each, returning a plain pointer into a const
   string, as in C; the game stores the result as char *. */
char *__cdecl strchr(const char *text, int character);
char *__cdecl strrchr(const char *text, int character);
char *__cdecl strstr(const char *text, const char *pattern);
char *__cdecl strpbrk(const char *text, const char *accept);

/* Microsoft's case-blind compare of at most count characters (0 for equal
   text); the port's runtime defines it. */
int __cdecl _strnicmp(const char *a, const char *b, size_t count);

PORT_EXTERN_C_END

#endif /* PORT_STRING_H */
