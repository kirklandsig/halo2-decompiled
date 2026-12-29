/* Physics memory statistics for the page pool used while the simulation runs. */

#ifndef PHYSLIB_RUNTIME_POOL_H
#define PHYSLIB_RUNTIME_POOL_H

#include "base_definitions.h"

class c_physlib_abstract_allocator;
enum { k_physlib_runtime_class_count = 16 };

struct s_physics_pool_statistics
{
	long allocator_size_bytes; /* The whole pool with all its pages, however few blocks are live. */
	long pages, used_pages, page_size, free_size;
	float used_fraction;
	struct s_entry { long size, stride, count, used; } entries[k_physlib_runtime_class_count];
	long metadata_size, entry_count;
};

/* The caller must pass the runtime page pool. pages is the fixed limit of 118. used_pages counts
   pages taken so far. free_size counts free bytes on the current small-block page, including the
   end address, so it starts at one before the first page is taken.
   used_fraction is the fraction of the whole pool occupied by live blocks.
   metadata_size is zero and the per-class entries are cleared. */
void __fastcall physlib_runtime_pool_get_statistics(
	c_physlib_abstract_allocator *memory, s_physics_pool_statistics *statistics);

#endif
