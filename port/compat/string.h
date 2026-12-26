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

/* With /Oi the console compiler copies a constant size forward, first
   in four-byte words and then in bytes. visible_geometry_reset spreads
   the cleared first entry across the array by copying it one entry up.

   For a variable size the library handles overlap like memmove. The
   virtual keyboard needs that order to insert a character at the cursor.
   Files built without /Oi have no constant-size copies that overlap
   upwards, so the same rule works there too. */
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
