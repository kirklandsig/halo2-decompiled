// @flags /O2 /arch:SSE /Gr
// Uploads and game states begin with the unpacked size, high byte first.

#include "zlib_block_compress.h"
#include "loop_allocator_zlib.h"
#include "texture_cache_allocation_retry.h"
#include "zlib_inflate_streams.h"

enum { k_zlib_compression_pool_size = 0x4b000 };

#define BYTE_SWAP_LONG(v) ((((v) & 0xff0000) | ((v) >> 16)) >> 8 | ((((v) << 16) | ((v) & 0xff00)) << 8))

// The original compiler must keep the size check out of line.
__declspec(noinline) dword zlib_block_get_unpacked_size(void *block, dword size);

// Gets the unpacked size from the first four bytes of a compressed block, or 0 if it is too short.
// @retail 0x199560
dword zlib_block_get_unpacked_size(void *block, dword size)
{
	dword result = 0;

	if (size >= k_zlib_block_header_size)
	{
		result = BYTE_SWAP_LONG(*(dword *)block);
	}
	return result;
}

// Reserve space for the size prefix. On success compressed_size includes it.
// @retail 0x1995a0
bool zlib_block_compress(byte const *source, dword source_size, byte *destination, long *compressed_size,
	dword capacity, long level)
{
	bool result = false;
	if (capacity >= k_zlib_block_header_size)
	{
		s_loop_allocator *pool = (s_loop_allocator *)texture_cache_borrow_with_timeout(
			k_zlib_compression_pool_size, 0, 0, 0, k_zlib_cache_updates, k_zlib_borrow_timeout_seconds);
		if (pool)
		{
			loop_allocator_initialize(pool, k_zlib_compression_pool_size - k_zlib_pool_overhead, "zlib pool", NULL);
			pool->disables_compaction = true;
			pool->reuses_gaps = true;

			// Leave the size prefix outside the compressed stream.
			*(dword *)destination = BYTE_SWAP_LONG(source_size);
			// The callbacks take the address of the pool pointer.
			s_loop_allocator *allocator = pool;
			*compressed_size = capacity - k_zlib_block_header_size;
			if (zlib_pack_buffer(destination + k_zlib_block_header_size, compressed_size, source, source_size,
				level, loop_allocator_zalloc, loop_allocator_zfree, &allocator) == _zlib_ok)
			{
				*compressed_size += k_zlib_block_header_size;
				result = true;
			}
			texture_cache_take_back_block((long)pool);
		}
	}
	return result;
}
