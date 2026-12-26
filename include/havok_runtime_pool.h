/* Physics memory statistics for the page pool used while the simulation runs. */

#ifndef HAVOK_RUNTIME_POOL_H
#define HAVOK_RUNTIME_POOL_H

#include "base_definitions.h"

class c_havok_abstract_allocator;
enum { k_havok_runtime_class_count = 16 };

struct s_physics_pool_statistics
{
	long allocator_size_bytes; /* The whole pool with all its pages, however few blocks are live. */
	long pages, used_pages, page_size, free_size;
	float used_fraction;
	struct s_entry { long size, stride, count, used; } entries[k_havok_runtime_class_count];
	long metadata_size, entry_count;
};

/* Report the page count, free bytes on the current small-block page and the fraction of all
   118 pages occupied by live blocks. The caller must pass the runtime page pool.
   The free count includes the end address, so it starts at one before the first page is taken.
   The per-class entries are cleared. */
void __fastcall havok_runtime_pool_get_statistics(
	c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics);

#endif
