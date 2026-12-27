/* The cache loads model and level geometry from the map as needed. It also loads the animation
   weights and curves that let a unit move in time with a sound. */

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
	/* Raises the read priority unless the read is urgent or the caller waits for it.
	   During a loading wait, the cache treats required reads as urgent for either
	   all blocks or just the level structure and its lightmap, depending on the wait mode. */
	_geometry_block_raised_priority_bit = 3,
	k_geometry_block_raised_priority_flag = 1 << _geometry_block_raised_priority_bit,
	k_geometry_block_read_and_wait = k_geometry_block_read_flag | k_geometry_block_wait_flag,
};

/* Each tag keeps the file location and cache slot for its block. The loader reads the same record
   as s_fixup_group for its typed resource array. Sizes and offsets are in bytes. */
struct s_geometry_block_info
{
	long block_offset;  /* The high two bits select the map file. The low 30 give the byte offset. */
	long block_size;
	long section_data_size;
	long resource_data_size;
	long resource_count;
	void *resources;  /* Fixup entries for arrays, data and vertex buffers. */
	/* Loading uses the low word to find the owner's slot. Unloading compares both words of the tag index. */
	union /* one field, read as two types to match the original's code */
	{
		short owner_tag_index_low;
		long owner_tag_index;
	};
	short owner_tag_section_offset;  /* From this record to the section pointer in the tag. */
	bool runtime_linked;  /* The loader has fixed the pointers in memory. */
	byte flags;  /* Bit 2 marks a queued preload request and prevents queuing another. Unloading the tag can leave it set. */
	long cache_block_index;  /* NONE until pages are reserved. */
};

/* Starts or checks a cache read and returns true when the block is in memory and its pointers
   are ready to use. The first call that sees the completed read sets the pointers to the section
   and its resources. The block's pages stay protected from eviction this frame. Zero flags check
   an existing read without starting one. This check can give an unfinished optional read
   the same queue priority as a read that a caller waits for. The check itself does not wait.
   The read flag can start a read if section_data_size
   is positive and resource_data_size is nonnegative. Explicit waits are disabled by default. On the last frame
   of a cache loading wait, required reads can still block. Only required reads signal the need
   for recovery when the cache runs out of space. */
bool geometry_cache_block_acquire(s_geometry_block_info *block, dword flags);

#endif
