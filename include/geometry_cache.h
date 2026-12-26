/* A block of tag data that is read from the map's cache file on demand (geometry_cache_blocks.cpp). The
   geometry of models and levels is kept in such blocks, and each sound promotion holds one. */
#ifndef GEOMETRY_CACHE_H
#define GEOMETRY_CACHE_H

#include "base_definitions.h"

/* This 0x24-byte record locates a block in the cache file and identifies its owner. cache_block_index
   is NONE until memory is assigned. Bit 2 of flags marks a queued request. Once fixup_group_apply
   has fixed the pointers, runtime_linked is true. The fixup code reads the start of this record as
   s_fixup_group (geometry_fixups.h). */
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

enum
{
	k_geometry_block_wait_flag = 1,
	k_geometry_block_read_flag = 2,  /* start a read if the block is not in memory */
	k_geometry_block_optional_flag = 4,
	k_geometry_block_in_background_flag = 8,
	k_geometry_block_read_and_wait = k_geometry_block_read_flag | k_geometry_block_wait_flag,
};

/* Returns true when the block is ready. */
bool geometry_cache_block_acquire(s_geometry_block_info *block, dword flags);

#endif
