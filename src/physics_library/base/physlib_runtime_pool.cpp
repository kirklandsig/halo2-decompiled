// @flags /O2 /arch:SSE /Gr
/* The page pool supplies the physics library's memory while the simulation runs. It groups blocks by size.
   This file sets the pool up and reports how much of its 118 pages is in use. */

#include <string.h>
#include "base_definitions.h"
#include "physlib_memory_pools.h"
#include "physlib_runtime_pool.h"

enum
{
    k_pool_page_overhead = 0x40, /* Small blocks leave the last 64 bytes of a page unused. */
    k_pool_scratch_stack_bytes = 0x4000
};

/* Gives the number of the size class: 1 through 16 for requests up to 8192 bytes, NONE for larger ones. */
static __forceinline long pool_size_class(long size)
{
    if (size <= 8)
        return 1;
    if (size <= 16)
        return 2;
    if (size <= 32)
        return 3;
    if (size <= 48)
        return 4;
    if (size <= 64)
        return 5;
    if (size <= 96)
        return 6;
    if (size <= 128)
        return 7;
    if (size <= 160)
        return 8;
    if (size <= 192)
        return 9;
    if (size <= 256)
        return 10;
    if (size <= 320)
        return 11;
    if (size <= 512)
        return 12;
    if (size <= 1024)
        return 13;
    if (size <= 2048)
        return 14;
    if (size <= 4096)
        return 15;
    if (size <= 8192)
        return 16;
    return NONE;
}

/* Initialize an empty page pool and its scratch stack.
   Build a lookup for each byte size through 512 and each kilobyte through 8 KB.
   The last size recorded for each class is its block size.
   The pool's storage starts with the first 16 KB of the scratch stack, aligned to 16 bytes. The pages follow. */
// @retail 0x22c3e0
c_physlib_page_pool_allocator::c_physlib_page_pool_allocator()
{
    current_page = 0;
    current_page_end = 0;
    current_page_cursor = 0;
    page_count = 0;
    memset(total_block_counts, 0, sizeof(total_block_counts));
    memset(free_block_counts, 0, sizeof(free_block_counts));
    for (long i = k_physlib_page_class_count - 1; i >= 0; i--)
        free_lists[i] = 0;
    for (long size = 0; size <= k_physlib_small_request_limit; size++)
    {
        long size_class = pool_size_class(size);
        small_classes[size] = (byte)size_class;
        class_sizes[size_class] = size;
    }
    for (long i = 0; i < k_physlib_large_class_count; i++)
    {
        long size = (i + 1) * 0x400;
        long size_class = pool_size_class(size);
        large_classes[i] = size_class;
        class_sizes[size_class] = size;
    }
    pool_statistics[0] = 0;
    pool_statistics[1] = 0;
    pool_statistics[2] = 0;
    pool_statistics[3] = 0;
    page_size = k_pool_page_size;
    page_overhead = k_pool_page_overhead;
    physlib_allocator_set_stack_buffer((void *)(((dword)pages + 0xf) & ~0xf), k_pool_scratch_stack_bytes);
}

// Reports the runtime pool's size, page counts, page size and usage. The per-class entries are cleared.
// The free byte count on the current small-block page is one too high because it includes current_page_end,
// the first byte past the usable space. The fraction counts bytes in live blocks on all pages.
// @retail 0x22cb00
void physlib_runtime_pool_get_statistics(c_physlib_abstract_allocator *memory, s_physics_pool_statistics *statistics)
{
    c_physlib_page_pool_allocator *storage = (c_physlib_page_pool_allocator *)memory;
    statistics->allocator_size_bytes = (long)sizeof(c_physlib_page_pool_allocator);
    statistics->pages = k_pool_page_limit;
    statistics->used_pages = storage->page_count;
    statistics->page_size = k_pool_page_size;
    statistics->free_size = storage->current_page_end - storage->current_page_cursor + 1;
    long used_bytes = 0;
    // The allocator leaves class zero unused.
    for (long i = k_physlib_page_class_count - 2; i >= 0; --i)
    {
        used_bytes += (storage->total_block_counts[i + 1] - storage->free_block_counts[i + 1]) * storage->class_sizes[i + 1];
    }
    statistics->used_fraction = (real)used_bytes * (1.0f / k_physlib_pool_capacity_bytes);
    statistics->entry_count = (long)NUMBEROF(statistics->entries);
    statistics->metadata_size = 0;
    memset(statistics->entries, 0, sizeof(statistics->entries));
}

/* Gives the fraction of the pool in use. It counts bytes in live blocks across all 118 pages of 8192 bytes each. */
// @retail 0x22cb90
real c_physlib_page_pool_allocator::get_used_fraction(void)
{
    c_physlib_page_pool_allocator *storage = this;
    long used_bytes = 0;
    // The allocator leaves class zero unused.
    for (long i = k_physlib_page_class_count - 2; i >= 0; --i)
    {
        used_bytes += (storage->total_block_counts[i + 1] - storage->free_block_counts[i + 1]) * storage->class_sizes[i + 1];
    }
    return (real)used_bytes * (1.0f / k_physlib_pool_capacity_bytes);
}
