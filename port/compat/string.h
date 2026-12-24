/* port/compat/string.h: the memory and string calls the game makes, each
   __cdecl (see port_crt.h for why the port declares the C library itself).
   Like the console's <string.h>, it also gives the wide string calls
   (wcsncpy and kin, from wchar.h): several game files include only this
   header and copy 16-bit text. memcpy takes the console's two copies (see
   the end of the file). */

#ifndef PORT_STRING_H
#define PORT_STRING_H

#include "port_crt.h"
#include "wchar.h"

PORT_EXTERN_C_BEGIN

/* memory blocks */
void *__cdecl memset(void *destination, int value, size_t count);
/* memcpy as the console's library behaves for the game: overlapping blocks
   are copied as memmove copies them (port_memcpy on an ELF host; see the
   macro below for the compiler's own copy) */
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

/* The two copies a memcpy is on the console, which differ only where the
   blocks overlap, and the game relies on both:

   - Microsoft's compiler expands a memcpy of a constant size inline (with
     /Oi, which /O2 includes, or #pragma intrinsic(memcpy)) as a forward
     copy: dwords first (rep movsd), then the bytes left over (rep movsb),
     each in increasing address order. visible_geometry_reset
     (src/render_visibility_lists.cpp) relies on it: it clears an array by copying
     its cleared first entry over the rest, one entry up, and the forward
     copy carries that entry through the whole array.
   - A memcpy of a size known only when it runs is a call to the library's
     memcpy (the game's call graph: functions in /O2 files call it for
     those sizes only), and the game moves text within one buffer with it:
     the virtual keyboard's insert and backspace (src/screen_text_entry.cpp)
     shift the text after the cursor one character up or down, and the
     cursor moves, so an insertion inside the text overlaps upward. That
     works on the console, so its library copies overlapping blocks as
     memmove does; a host's memcpy need not (overlap is undefined in C).

   So a memcpy whose size is a constant takes the forward copy, and any
   other the library's. The rule is the compiler's for /Oi; in /O1 files
   without it a constant size calls the library too, which differs only for
   an overlapping copy upward of a constant size, and a scan of the game's
   calls finds none there. A copy the compiler makes by itself (an aggregate assigned) never
   overlaps and calls the host's memcpy. */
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
