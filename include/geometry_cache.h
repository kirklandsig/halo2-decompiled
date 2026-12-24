/* A block of tag data that is read from the map's cache file on demand (geometry_cache_blocks.cpp). The
   geometry of models and levels is kept in such blocks, and each sound promotion holds one. */
#ifndef GEOMETRY_CACHE_H
#define GEOMETRY_CACHE_H

#include "base_definitions.h"

/* Where a block lies in the cache file, its size, the tag that owns it and its state in the geometry cache.
   cache_block_index is NONE while the block has no memory; runtime_linked is set once its pointers are fixed
   up and it can be used; bit 2 of flags is set while it waits in the request list. fixup_group_apply
   (timing_counters_and_fixups.h) reads the same 0x24 bytes as s_fixup_group. */
struct s_geometry_block_info
{
	long block_offset;
	long block_size;
	long section_data_size;
	long resource_data_size;
	long resource_count;
	void *resources;
	short owner_tag_index;
	byte unknown1a[2];
	short owner_tag_section_offset;
	bool runtime_linked;
	byte flags;
	long cache_block_index;
};

/* True when the block is ready to use. Bits of flags: 0 wait for the read, 1 start the read if needed,
   2 the block is optional, 3 read it in the background. */
bool geometry_cache_block_acquire(s_geometry_block_info *block, dword flags);

#endif
