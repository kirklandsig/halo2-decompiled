// @flags /O2 /GL-
// Havok (third-party physics library): fills a buffer with one byte value.
#include <string.h>

// Fills a block with one byte value.
// @retail 0x2d8de0
void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size)
{
    memset(buffer, value, size);
}
