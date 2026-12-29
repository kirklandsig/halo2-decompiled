/* The physics library copies bytes between blocks that do not overlap. */

#ifndef PHYSLIB_MEMORY_COPY_H
#define PHYSLIB_MEMORY_COPY_H

void __cdecl physlib_memory_copy_bytes(void *destination, void const *source, long count);

#endif
