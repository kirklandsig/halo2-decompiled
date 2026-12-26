// @flags /O2 /Gr /arch:SSE
/* Unpacking of a data block in the format that zlib_block_compress writes. */

#include "zlib_block_compress.h"
#include "zlib_block_decompress.h"
#include "loop_allocator_zlib.h"
#include "texture_cache_allocation_retry.h"
#include "zlib_inflate_streams.h"

enum { k_zlib_decompression_pool_size = 0x10000 };

// The original compiler must keep the size check out of line.
__declspec(noinline) dword zlib_block_get_unpacked_size(void *block, dword size);

// The header sets the output capacity. Return the actual number of bytes unpacked.
// The game skips the header but passes the full block size, overstating the input by four bytes.
// @retail 0x199740
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size)
{
	bool result = false;
	s_loop_allocator *pool = (s_loop_allocator *)texture_cache_borrow_with_timeout(
		k_zlib_decompression_pool_size, 0, 0, 0, k_zlib_cache_updates, k_zlib_borrow_timeout_seconds);
	if (pool)
	{
		loop_allocator_initialize(pool, k_zlib_decompression_pool_size - k_zlib_pool_overhead, "zlib pool", NULL);
		pool->disables_compaction = true;
		pool->reuses_gaps = true;

		// The callbacks take the address of the pool pointer.
		s_loop_allocator *allocator = pool;
		*decompressed_size = zlib_block_get_unpacked_size(buffer, size);
		if (zlib_unpack_buffer(destination, decompressed_size, buffer + k_zlib_block_header_size, size,
			loop_allocator_zalloc, loop_allocator_zfree, &allocator) == _zlib_ok)
			result = true;
		texture_cache_take_back_block((long)pool);
	}
	return result;
}
