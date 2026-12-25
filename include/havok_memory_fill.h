/* Havok fills a buffer by repeating the low byte of the supplied value. */

#ifndef HAVOK_MEMORY_FILL_H
#define HAVOK_MEMORY_FILL_H

void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size);

#endif
