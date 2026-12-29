/* The cache loads model and level geometry from the map as needed. It also loads the animation
   weights and curves that let a unit move in time with a sound. A tag is the map record
   that describes an asset such as a model. */

#ifndef GEOMETRY_CACHE_H
#define GEOMETRY_CACHE_H

#include "base_definitions.h"

/* Requests to geometry_cache_block_acquire, separate from the flags stored in a block. */
enum
{
	k_geometry_block_resident_only = 0,  /* asks for no read and no wait */
	k_geometry_block_wait_flag = 1,
	_geometry_block_read_bit = 1,
	k_geometry_block_read_flag = 1 << _geometry_block_read_bit,  /* start a read if the block is not in memory */
	_geometry_block_optional_bit = 2,
	k_geometry_block_optional_flag = 1 << _geometry_block_optional_bit,
	/* Requests priority 5 instead of optional (1) or required (2).
	   An enabled explicit wait takes precedence at 7. A new urgent read starts at 2.
	   The comment on geometry_cache_block_acquire says which reads are urgent. */
	_geometry_block_raised_priority_bit = 3,
	k_geometry_block_raised_priority_flag = 1 << _geometry_block_raised_priority_bit,
	k_geometry_block_read_and_wait = k_geometry_block_read_flag | k_geometry_block_wait_flag,
};

/* File location and cache slot for one of a tag's blocks. Each model section has its own record.
   Sizes and offsets are in bytes. The loader reads the start as s_fixup_group for its typed
   resource array. Each fixup tells the loader where to put an address or vertex buffer.
   A loaded block holds an eight-byte header, then the section, then the resource data to which
   the fixups point. */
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
	short owner_tag_section_offset;  /* From this record to s_fixup_pointer.count, followed by the section pointer. */
	bool runtime_linked;  /* The loader has fixed the pointers in memory. */
	byte flags;  /* Bit 2 marks a queued preload request and prevents queuing another. Unloading the tag can leave it set. */
	long cache_block_index;  /* NONE until pages are reserved. */
};

/* Starts or checks a cache read and returns true once the cache has linked the block.
   The first caller to see completion sets the pointers without checking the byte count,
   even after a failed seek or short read. The block's pages stay protected from eviction this frame.
   A new read requires the read flag, a positive section size and a nonnegative resource size.
   Only required reads signal the need for recovery when space runs out.

   For an unfinished read, any increase in recorded priority requests wait priority (7)
   from the queue. Even zero flags can raise an optional read this way without starting
   a read or waiting for it.

   Explicit waits are disabled by default. A loading wait covers either all tags or just level
   geometry and lightmaps. Within that set, a request with the read flag and no optional flag
   becomes urgent unless it already waits explicitly. To make room for a new urgent read
   or an explicit wait, the cache can evict idle blocks after two unused frames instead of six.
   The last frame of the loading wait blocks on urgent reads even though they start at priority 2. */
bool geometry_cache_block_acquire(s_geometry_block_info *block, dword flags);

#endif
