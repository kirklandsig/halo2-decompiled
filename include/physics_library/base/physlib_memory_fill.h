/* The physics library fills a buffer by repeating the low byte of the supplied value. */

#ifndef PHYSLIB_MEMORY_FILL_H
#define PHYSLIB_MEMORY_FILL_H

void __cdecl physlib_memory_fill_bytes(void *buffer, int value, unsigned long size);

#endif
