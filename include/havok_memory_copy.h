/* Havok copies bytes between blocks that do not overlap. */

#ifndef HAVOK_MEMORY_COPY_H
#define HAVOK_MEMORY_COPY_H

void __cdecl havok_memory_copy_bytes(void *destination, void const *source, long count);

#endif
