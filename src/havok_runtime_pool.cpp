// @flags /O2 /arch:SSE /Gr

#include <string.h>
#include "base_definitions.h"
#include "havok_memory_pools.h"
#include "havok_runtime_pool.h"

/* The runtime pool groups blocks by size and reports how much of its 118 pages is in use.
   Requests up to 8192 bytes use classes 1 through 16. Larger requests return NONE. */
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

/* Build a lookup for each byte size through 512 and each kilobyte through 8 KB.
   The last size recorded for each class is its block size. */
// @retail 0x22c3e0
c_havok_page_pool_allocator::c_havok_page_pool_allocator()
{
    current_page = 0;
    current_page_end = 0;
    current_page_cursor = 0;
    page_count = 0;
    memset(total_block_counts, 0, sizeof(total_block_counts));
    memset(free_block_counts, 0, sizeof(free_block_counts));
    for (long i = 16; i >= 0; i--)
        free_lists[i] = 0;
    for (long size = 0; size <= 0x200; size++)
    {
        long size_class = pool_size_class(size);
        small_classes[size] = (byte)size_class;
        class_sizes[size_class] = size;
    }
    for (long i = 0; i < 8; i++)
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
    page_overhead = 0x40;
    havok_allocator_set_stack_buffer((void *)(((dword)pages + 0xf) & ~0xf), 0x4000);
}


struct s_physics_pool_statistics
{
    long allocated, pages, used_pages, page_size, free_size;
    real used_fraction;
    struct s_entry { long size, stride, count, used; } entries[16];
    long metadata_size, entry_count;
};

// These three arrays start at class 1 in c_havok_page_pool_allocator.
// Index 0 here is the eight-byte class and index 15 is the 8192-byte class.
struct s_havok_page_pool_view
{
    byte unknown00[0x1c];
    long current_page_end;
    long current_page_cursor;
    byte unknown24[0x6c - 0x24];
    long class_sizes[16];
    byte unknownac[0xf0340 - 0xac];
    long page_count;
    byte unknownf0344[4];
    long total_block_counts[16];
    byte unknownf0388[4];
    long free_block_counts[16];
};

// free_size counts through current_page_end inclusive. used_fraction counts live blocks
// across all 118 pages, including blocks taken from earlier pages.
// @retail 0x22cb00
void havok_runtime_pool_get_statistics(c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics)
{
    s_havok_page_pool_view *storage = (s_havok_page_pool_view *)memory;
    statistics->allocated = 0xf03d0;
    statistics->pages = k_pool_page_limit;
    statistics->used_pages = storage->page_count;
    statistics->page_size = k_pool_page_size;
    statistics->free_size = storage->current_page_end - storage->current_page_cursor + 1;
    long used_bytes = 0;
    for (long i = 15; i >= 0; --i)
    {
        used_bytes += (storage->total_block_counts[i] - storage->free_block_counts[i]) * storage->class_sizes[i];
    }
    statistics->used_fraction = (real)used_bytes * (1.0f / k_havok_pool_capacity_bytes);
    statistics->entry_count = 16;
    statistics->metadata_size = 0;
    memset(statistics->entries, 0, sizeof(statistics->entries));
}

/* The fraction counts bytes in live blocks across all 118 pages of 8192 bytes each. */
// @retail 0x22cb90
real c_havok_page_pool_allocator::get_used_fraction(void)
{
    s_havok_page_pool_view *storage = (s_havok_page_pool_view *)this;
    long used_bytes = 0;
    for (long i = 15; i >= 0; --i)
    {
        used_bytes += (storage->total_block_counts[i] - storage->free_block_counts[i]) * storage->class_sizes[i];
    }
    return (real)used_bytes * (1.0f / k_havok_pool_capacity_bytes);
}
