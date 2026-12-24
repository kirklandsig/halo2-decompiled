#ifndef INDEX_CACHE_STORAGE_H
#define INDEX_CACHE_STORAGE_H

#include "base_definitions.h"

struct s_visible_geometry_entry
{
    dword render_flags;
    long tag;
    dword transform_table_handle;
    dword flags;
    byte draw_context[0x10];
};

struct s_index_cache
{
    long index;
    short count;
    short unknown06;
    long values[256];
};

struct s_render_index_cache_block
{
    s_visible_geometry_entry entries[32];
    long index;
    short count;
    short unknown406;
};

// The 0x408-byte blocks have record storage followed by their metadata, and the indices of up to 32 records follow
// the last block. The code numbers the blocks from 1: retail's storage starts with block 1 (0x4c6700) and ends at
// 0x4c8780, and the room of block 0 belongs to the end of g_placement_visible_cells there.
struct s_index_cache_storage
{
    struct
    {
        s_render_index_cache_block blocks[9];
        word indices[32];
    } records;
};
typedef char assert_index_cache_storage_size[(sizeof(s_index_cache_storage) == 0x4c8780 - 0x4c62f8) ? 1 : -1];

extern s_index_cache_storage g_first_person_light_cache;
#define g_first_person_light_entries (g_first_person_light_cache.records.blocks[1].entries)
// The older metadata view starts at block 1's index field; the "values" of its eighth entry are the indices.
#define g_first_person_light_records ((s_index_cache *)&g_first_person_light_cache.records.blocks[1].index)

#endif
