// @flags /O2 /Gr /arch:SSE
/* Unpacking of a data block in the format that zlib_block_compress writes. */

#include "zlib_block_compress.h"
#include "zlib_block_decompress.h"
#include "loop_allocator_zlib.h"
#include "texture_cache_allocation_retry.h"
#include "zlib_inflate_streams.h"
#include "port_differences.h"

enum { k_zlib_decompression_pool_size = 0x10000 };

// Reads the unpacked byte count from the block header. Returns zero if the header is incomplete.
// Keep zlib_block_get_unpacked_size out of line to match the original's code.
__declspec(noinline) dword zlib_block_get_unpacked_size(void *block, dword size);

// Unpacks a block of size bytes, including the header. The caller must provide room for the byte count
// in the header. On success, returns true and writes the actual byte count to decompressed_size.
// The matching build tells zlib that size bytes follow the header, four too many.
// @retail 0x199740
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size)
{
	bool result = false;
	// The pool has no user data or callbacks. Without a release callback, we must return it ourselves.
	s_loop_allocator *pool = (s_loop_allocator *)texture_cache_borrow_with_timeout(
		k_zlib_decompression_pool_size, 0, 0, 0, k_zlib_cache_updates, k_zlib_borrow_timeout_seconds);
	if (pool)
	{
		loop_allocator_initialize(pool, k_zlib_decompression_pool_size - k_loop_allocator_overhead, "zlib pool", NULL);
		pool->disables_compaction = true;
		pool->reuses_gaps = true;

		// The callbacks take the address of the pool pointer.
		s_loop_allocator *allocator = pool;
		*decompressed_size = zlib_block_get_unpacked_size(buffer, size);
		// The PC version subtracts the header so the decoder cannot read past truncated input.
		// The matching build passes the full block size to match the original's code.
		if (zlib_unpack_buffer(destination, decompressed_size, buffer + k_zlib_block_header_size,
			PORT_OR_CONSOLE(size > k_zlib_block_header_size ? size - k_zlib_block_header_size : 0, size),
			loop_allocator_zalloc, loop_allocator_zfree, &allocator) == _zlib_ok)
			result = true;
		texture_cache_take_back_block((long)pool);
	}
	return result;
}
