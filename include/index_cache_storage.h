// The first-person renderer groups visible geometry by light. Each of eight lights
// can refer to 32 entries, and a separate list gives the indices for the current view.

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

// Each 0x408-byte block ends with its light index and count. Up to 32 indices follow the last block.
// In the original layout, block 0 overlaps the end of g_placement_visible_cells.
// The cache runs from block 1 at g_first_person_light_entries to just before g_decal_color_pending.
struct s_index_cache_storage
{
    struct
    {
        s_render_index_cache_block blocks[9];
        word indices[32];
    } records;
};
typedef char assert_index_cache_storage_size[(sizeof(s_index_cache_storage) == 0x4c8780 - 0x4c62f8) ? 1 : -1];

// The metadata view starts at the index in block 1. Its eighth entry holds the indices.
extern s_index_cache_storage g_first_person_light_cache;


#endif
