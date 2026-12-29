/* Declare the memory and string calls that game files use. Some files
   include only this header for 16-bit strings, so it also includes wchar.h.
   The game relies on two different copy orders for overlapping blocks. */

#ifndef PORT_STRING_H
#define PORT_STRING_H

#include "port_crt.h"
#include "wchar.h"

PORT_EXTERN_C_BEGIN

/* memory blocks */
void *__cdecl memset(void *destination, int value, size_t count);
void *__cdecl memcpy(void *destination, const void *source, size_t count) PORT_MICROSOFT(memcpy);
void *__cdecl memmove(void *destination, const void *source, size_t count);
int __cdecl memcmp(const void *a, const void *b, size_t count);

/* text */
size_t __cdecl strlen(const char *text);
char *__cdecl strcpy(char *destination, const char *source);
char *__cdecl strncpy(char *destination, const char *source, size_t count);
int __cdecl strcmp(const char *a, const char *b);
int __cdecl strncmp(const char *a, const char *b, size_t count);
size_t __cdecl strspn(const char *text, const char *accept);

/* Use the C search signatures. The game stores the result in a char *
   even when the input is const. */
char *__cdecl strchr(const char *text, int character);
char *__cdecl strrchr(const char *text, int character);
char *__cdecl strstr(const char *text, const char *pattern);
char *__cdecl strpbrk(const char *text, const char *accept);

/* Compare up to count characters, ignoring case for ASCII letters only. */
int __cdecl _strnicmp(const char *a, const char *b, size_t count);

PORT_EXTERN_C_END

/* Copy forward in four-byte words, then copy the remaining bytes.
   Return the destination. The memcpy macro uses this helper when
   the compiler knows the size at compile time.

   This matches the console's /Oi option for inline library calls.
   visible_geometry_reset relies on forward copying to spread one
   cleared entry through the array. Without /Oi the console calls
   the library even for constant sizes. Those files have no such
   overlap with the destination above the source.

   Variable sizes use memmove order so the virtual keyboard can shift
   text to the right before inserting a character. Copies the compiler
   generates for structure assignments never overlap. The compiler can copy
   inline or call memcpy. That call uses the host's memcpy, except on the Mac,
   where it uses the game image's own memcpy. */
static __inline void *port_memcpy_forward(void *destination, const void *source, size_t count)
{
	unsigned char *to = (unsigned char *)destination;
	const unsigned char *from = (const unsigned char *)source;
	size_t i;
	for (i = count >> 2; i; i--, to += 4, from += 4) {
		/* one dword read, then written, as rep movsd moves it */
		unsigned int word;
		__builtin_memcpy(&word, from, 4);
		__builtin_memcpy(to, &word, 4);
	}
	for (i = count & 3; i; i--)
		*to++ = *from++;
	return destination;
}

#define memcpy(destination, source, count) \
	(__builtin_constant_p(count) \
		? port_memcpy_forward((destination), (source), (count)) \
		: memcpy((destination), (source), (count)))

#endif /* PORT_STRING_H */
