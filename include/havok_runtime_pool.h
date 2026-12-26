/* Physics memory statistics for the page pool used while the simulation runs. */

#ifndef HAVOK_RUNTIME_POOL_H
#define HAVOK_RUNTIME_POOL_H

class c_havok_abstract_allocator;
struct s_physics_pool_statistics;

/* Report free bytes on the current page and the fraction of all pages occupied by live blocks.
   The per-class entries are cleared. */
void __fastcall havok_runtime_pool_get_statistics(
	c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics);

#endif
