/* An exclusive-or checksum of a buffer, written in assembly to work on 8 bytes at a time. */

#ifndef CHECKSUM_MMX_H
#define CHECKSUM_MMX_H

#include "base_definitions.h"

/* The exclusive-or of a buffer's 8-byte words, whose two halves are then combined to 32 bits. */
dword __stdcall checksum_buffer_mmx(void const *buffer, dword buffer_size);

#endif
