/* Havok uses the same allocator for plain string copies and shared strings with a header. */

#ifndef HAVOK_STRING_DUPLICATE_H
#define HAVOK_STRING_DUPLICATE_H

char *__cdecl havok_string_allocate_copy(const char *string);

#endif
