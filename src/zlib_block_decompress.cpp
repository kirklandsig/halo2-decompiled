// @flags /O2 /Gr /arch:SSE
/* Unpacking of a data block in the format that zlib_block_compress writes. */

#include "base_definitions.h"
#include "physical_memory.h"
#include "loop_allocator.h"
#include "texture_cache_allocation_retry.h"
#include <xtl.h>
#include "zlib_block_decompress.h"
#include "texture_cache_bitmaps.h"
#include "loop_allocator_zlib.h"
#include "zlib_inflate_streams.h"
#include "record_pool.h"

__declspec(noinline) dword zlib_block_get_unpacked_size(void *data, dword size);

typedef void *(__stdcall *block_allocate)(void *, long, long);
typedef void (__stdcall *block_free)(void *, void *);

// Uses the header size as the destination capacity. On success, writes the actual byte count to
// decompressed_size and returns true. The original passes the whole block size for the data after
// the header, which overstates the available input by four bytes.
// @retail 0x199740
bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size)
{
    bool result = false;
    s_loop_allocator *pool = (s_loop_allocator *)texture_cache_borrow_with_timeout(0x10000, 0, 0, 0, 90, 1.0f);
    if (pool)
    {
        loop_allocator_initialize(pool, 0xffb0, "zlib pool", NULL);
        pool->disables_compaction = true;
        pool->reuses_gaps = true;
        s_loop_allocator *allocator = pool;
        *decompressed_size = zlib_block_get_unpacked_size(buffer, size);
        if (zlib_unpack_buffer(destination, decompressed_size, buffer + 4, size, loop_allocator_zalloc, loop_allocator_zfree, &allocator) == 0)
            result = true;
        texture_cache_take_back_block((long)pool);
    }
    return result;
}
