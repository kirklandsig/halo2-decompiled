/* The physics name registry owns a separate copy of each name it stores. */

#ifndef PHYSLIB_STRING_DUPLICATE_H
#define PHYSLIB_STRING_DUPLICATE_H

/* Allocates and returns a copy including the terminating zero.
   The caller frees the copy with the physics allocator's deallocate. */
char *__cdecl physlib_string_allocate_copy(const char *string);

#endif
