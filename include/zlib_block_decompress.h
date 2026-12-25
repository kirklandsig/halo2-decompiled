/* Unpacking of a data block in the format that zlib_block_compress writes. */

#ifndef ZLIB_BLOCK_DECOMPRESS_H
#define ZLIB_BLOCK_DECOMPRESS_H

#include "base_definitions.h"

/* Uses the header size as the destination capacity. On success, writes the actual byte count to
   decompressed_size and returns true. */
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

#endif
