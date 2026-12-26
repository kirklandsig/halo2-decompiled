/* The game packs uploads and the game state for a joining machine into length-prefixed zlib streams. */

#ifndef ZLIB_BLOCK_COMPRESS_H
#define ZLIB_BLOCK_COMPRESS_H

#include "base_definitions.h"

/* The prefix holds the unpacked byte count, high byte first. */
#define k_zlib_block_header_size ((long)sizeof(dword))

/* Reads the unpacked byte count from the prefix. Returns 0 if size is less than k_zlib_block_header_size. */
dword __fastcall zlib_block_get_unpacked_size(void *block, dword size);

/* Packs source_size bytes at the requested compression level (3 for uploads, 9 for a joining machine).
   Returns true and sets compressed_size to the total bytes including the prefix on success.
   If capacity is too small for the prefix or the texture cache cannot lend the workspace, returns
   false without writing. If packing stops before the stream ends, returns false with the prefix
   in place and compressed_size still set to the available bytes after it. */
bool __fastcall zlib_block_compress(
	byte const *source, dword source_size, byte *destination, long *compressed_size, dword capacity,
	long level);

#endif
