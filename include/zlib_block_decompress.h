/* Unpacks game state, playlists and other blocks written by zlib_block_compress. */

#ifndef ZLIB_BLOCK_DECOMPRESS_H
#define ZLIB_BLOCK_DECOMPRESS_H

#include "base_definitions.h"

/* The destination needs room for the unpacked length in the prefix. The decoder skips the prefix
   but still receives the full block size as its input length. Returns true with the actual byte count
   on success. On failure decompressed_size holds the advertised length, or stays unchanged if the
   texture cache could not lend the workspace. */
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

#endif
