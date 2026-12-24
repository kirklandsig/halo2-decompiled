// @flags /O2 /arch:SSE /Gr
/* Packing of data blocks, such as uploads and the game state for other machines. A packed block starts with
   four bytes that hold the unpacked size, high byte first, and the zlib data follows. */

#include "base_definitions.h"
#include "physical_memory.h"
#include "loop_allocator.h"
#include <xtl.h>

#define BYTE_SWAP_LONG(v) ((((v) & 0xff0000) | ((v) >> 16)) >> 8 | ((((v) << 16) | ((v) & 0xff00)) << 8))

__declspec(noinline) dword zlib_block_get_unpacked_size(void *data, dword size);

// Gets the unpacked size from the first four bytes of a compressed block, or 0 if it is too short.
// @retail 0x199560
dword zlib_block_get_unpacked_size(void *data, dword size)
{
	dword result = 0;

	if (size >= 4)
	{
		result = BYTE_SWAP_LONG(*(dword *)data);
	}
	return result;
}

extern s_physical_object *g_texture_cache_physical_memory;
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release);
void texture_cache_update_frame(void);
void texture_cache_take_back_block(long address);
double timing_ticks_to_seconds(__int64 ticks);
void *__stdcall loop_allocator_zalloc(void *opaque, long count, long size);
void __stdcall loop_allocator_zfree(void *opaque, void *address);
typedef void *(__stdcall *block_allocate)(void *, long, long);
typedef void (__stdcall *block_free)(void *, void *);
long __stdcall zlib_unpack_buffer(byte *destination, long *destination_size, byte const *source, long source_size, block_allocate allocate, block_free release, void *opaque);
long __stdcall zlib_pack_buffer(byte *destination, long *destination_size, byte const *source, long source_size, long level, block_allocate allocate, block_free release, void *opaque);

#include "texture_cache_allocation_retry.h"

// Borrows memory from the texture cache for the packing. It updates the cache after each of the first 90
// failures. Only later failures check the one-second timeout measured from the start.
static __forceinline s_loop_allocator *compression_pool_allocate(long size)
{
    s_loop_allocator *result = NULL;
    __int64 start = timing_read_timestamp_counter();
    if (g_texture_cache_physical_memory->page_count > 0)
    {
        long retries = 0;
        do
        {
            result = (s_loop_allocator *)texture_cache_borrow_memory(size, 0, 0, 0);
            if (!result)
            {
                if (retries < 90)
                {
                    retries++;
                    texture_cache_update_frame();
                }
                else
                {
                    __int64 elapsed = timing_read_timestamp_counter() - start;
                    if (elapsed < 0)
                        elapsed = 0;
                    if (!((real)timing_ticks_to_seconds(elapsed) < 1.0f))
                        break;
                    D3DDevice_KickPushBuffer();
                    D3DDevice_IsBusy();
                    SwitchToThread();
                }
            }
        } while (!result);
    }
    return result;
}

bool __stdcall zlib_block_decompress(byte *buffer, long size, byte *destination, long *decompressed_size);

/* Packs source into destination, which has room for capacity bytes. compressed_size gets the packed size with
   the four bytes of the header. Fails without memory for the packing or if the result does not fit. */
// @retail 0x1995a0
bool zlib_block_compress(byte const *source, dword source_size, byte *destination, long *compressed_size, dword capacity, long level)
{
    bool result = false;
    if (capacity >= 4)
    {
        s_loop_allocator *pool = compression_pool_allocate(0x4b000);
        if (pool)
        {
            loop_allocator_initialize(pool, 0x4afb0, "zlib pool", NULL);
            pool->disables_compaction = true;
            pool->reuses_gaps = true;
            *(dword *)destination = BYTE_SWAP_LONG(source_size);
            s_loop_allocator *allocator = pool;
            *compressed_size = capacity - 4;
            if (zlib_pack_buffer(destination + 4, compressed_size, source, source_size, level, loop_allocator_zalloc, loop_allocator_zfree, &allocator) == 0)
            {
                *compressed_size += 4;
                result = true;
            }
            texture_cache_take_back_block((long)pool);
        }
    }
    return result;
}
