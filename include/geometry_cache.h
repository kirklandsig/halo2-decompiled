/* The cache loads model and level geometry from the map as needed. Sound promotions also use these blocks. */

#ifndef GEOMETRY_CACHE_H
#define GEOMETRY_CACHE_H

#include "base_definitions.h"

/* Requests to geometry_cache_block_acquire, separate from the flags stored in a block. */
enum
{
	k_geometry_block_wait_flag = 1,
	_geometry_block_read_bit = 1,
	k_geometry_block_read_flag = 1 << _geometry_block_read_bit,  /* start a read if the block is not in memory */
	_geometry_block_optional_bit = 2,
	k_geometry_block_optional_flag = 1 << _geometry_block_optional_bit,
	_geometry_block_in_background_bit = 3,  /* Raises the priority of a read that need not wait. */
	k_geometry_block_in_background_flag = 1 << _geometry_block_in_background_bit,
	k_geometry_block_read_and_wait = k_geometry_block_read_flag | k_geometry_block_wait_flag,
};

/* Each tag keeps the file location and cache slot for its block. The loader reads the same record
   as s_fixup_group. Sizes and offsets are in bytes. */
struct s_geometry_block_info
{
	long block_offset;
	long block_size;
	long section_data_size;
	long resource_data_size;
	long resource_count;
	void *resources;  /* Fixup entries for arrays, data and vertex buffers. */
	/* Loading uses the slot alone. Unloading compares the full tag index. */
	union
	{
		short owner_tag_index;
		long owner_tag_datum_index;
	};
	short owner_tag_section_offset;  /* From this record to the section pointer in the tag. */
	bool runtime_linked;  /* The loader has fixed the pointers in memory. */
	byte flags;  /* Bit 2 marks a prediction on the request list. */
	long cache_block_index;  /* NONE until pages are reserved. */
};

/* Returns true once the block is linked and protects it for this frame. Zero flags check an existing
   read. The read flag can start one, and the wait flag asks to block until it finishes. The cache can
   suppress waits. Only required reads trigger recovery when the cache runs out of space. */
bool geometry_cache_block_acquire(s_geometry_block_info *block, dword flags);

#endif
