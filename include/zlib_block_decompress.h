/* Unpacks game state, playlists, the message of the day and disc error pictures in the block
   format used by zlib_block_compress. */

#ifndef ZLIB_BLOCK_DECOMPRESS_H
#define ZLIB_BLOCK_DECOMPRESS_H

#include "base_definitions.h"

/* size counts the whole block in bytes. The decoder starts after the four-byte prefix but receives
   size as its input length, overstating the available input by four bytes. The prefix gives the
   destination capacity. Returns true and sets decompressed_size to the actual byte count on success.
   On failure it holds the advertised length, or zero for a short prefix. It stays unchanged if the
   texture cache could not lend the workspace. */
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

#endif
