// @flags /O2 /Gr /arch:SSE
/* Unpacking of a data block in the format that zlib_block_compress writes. */

#include "base_definitions.h"
#include "physical_memory.h"
#include "loop_allocator.h"
#include "texture_cache_allocation_retry.h"
#include <xtl.h>

__declspec(noinline) dword zlib_block_get_unpacked_size(void *data, dword size);

void texture_cache_take_back_block(long address);
void *__stdcall loop_allocator_zalloc(void *opaque, long count, long size);
void __stdcall loop_allocator_zfree(void *opaque, void *address);
typedef void *(__stdcall *block_allocate)(void *, long, long);
typedef void (__stdcall *block_free)(void *, void *);
long __stdcall zlib_unpack_buffer(byte *destination, long *destination_size, byte const *source, long source_size, block_allocate allocate, block_free release, void *opaque);

// Unpacks a compressed block and returns its unpacked size; false if there is no memory or it is damaged. The
// destination must have room for the size in the block's header. The original passes the size of the whole
// block for the data behind the header, which is four bytes too many.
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
