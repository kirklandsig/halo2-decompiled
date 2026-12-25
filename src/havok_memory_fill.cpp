// @flags /O2 /GL-
// Havok fills a buffer by repeating the low byte of the supplied value.
#include <string.h>
#include "havok_memory_fill.h"

// @retail 0x2d8de0
void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size)
{
    memset(buffer, value, size);
}
