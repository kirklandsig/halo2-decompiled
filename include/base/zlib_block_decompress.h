/* Unpacks game state, playlists, the message of the day and disc error pictures in the block
   format used by zlib_block_compress. */

#ifndef ZLIB_BLOCK_DECOMPRESS_H
#define ZLIB_BLOCK_DECOMPRESS_H

#include "base_definitions.h"

/* Unpacks a block of size bytes into destination and returns true on success. The caller must provide room
   for the byte count in the block's four-byte prefix. On success, decompressed_size holds the actual byte
   count. On failure it holds the count from the prefix, or zero for a block shorter than that. It stays
   unchanged if the texture cache cannot lend the workspace.
   The original tells the decoder that size bytes follow the prefix, four too many. The PC version passes
   size minus the four bytes of the prefix, or zero if the block holds no more than the prefix. */
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

#endif
