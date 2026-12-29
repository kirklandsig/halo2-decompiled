/* The game packs uploads and the game state for a joining machine into zlib streams. A prefix in front of
   each stream gives its unpacked size. */

#ifndef ZLIB_BLOCK_COMPRESS_H
#define ZLIB_BLOCK_COMPRESS_H

#include "base_definitions.h"

/* The prefix holds the unpacked byte count, high byte first. */
#define k_zlib_block_header_size ((long)sizeof(dword))

/* Reads the unpacked byte count from the prefix. Returns 0 if size is less than k_zlib_block_header_size. */
dword __fastcall zlib_block_get_unpacked_size(void *block, dword size);

/* Returns true if it packs all source_size bytes at the requested compression level.
   Uploads use level 3. The sender uses level 9 for game state sent to a joining machine.
   On success compressed_size gives the total
   bytes including the prefix. If capacity is too small for the prefix or the texture cache cannot lend
   the workspace, returns false without writing. If packing stops before the stream ends, returns false
   with the prefix in place and compressed_size still set to the available bytes after it. */
bool __fastcall zlib_block_compress(
	byte const *source, dword source_size, byte *destination, long *compressed_size, dword capacity,
	long level);

#endif
