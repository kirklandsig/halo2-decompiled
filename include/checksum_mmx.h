/* An exclusive-or checksum of a buffer, written in assembly to work on 8 bytes at a time. */

#ifndef CHECKSUM_MMX_H
#define CHECKSUM_MMX_H

#include "base_definitions.h"

/* XORs the complete eight-byte words in buffer_size bytes, mixing in a seed for an odd word count.
   Returns the XOR of the two halves. Trailing bytes do not count. */
dword __stdcall checksum_buffer_mmx(void const *buffer, dword buffer_size);

#endif
