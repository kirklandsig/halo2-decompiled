/* Packing of data blocks, such as uploads and the game state for other machines. */

#ifndef ZLIB_BLOCK_COMPRESS_H
#define ZLIB_BLOCK_COMPRESS_H

#include "base_definitions.h"

// The game prefixes each stream with the unpacked byte count, high byte first.
#define k_zlib_block_header_size ((long)sizeof(dword))

/* Gets the unpacked size from the first four bytes of a compressed block, or 0 if it is too short. */
dword __fastcall zlib_block_get_unpacked_size(void *block, dword size);

/* Packs source into destination, which has room for capacity bytes. compressed_size gets the packed size
   with the four bytes of the header. Fails without memory for the packing or if the result does not
   fit. */
bool __fastcall zlib_block_compress(
	byte const *source, dword source_size, byte *destination, long *compressed_size, dword capacity,
	long level);

#endif
