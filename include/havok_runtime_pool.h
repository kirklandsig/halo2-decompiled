#ifndef HAVOK_RUNTIME_POOL_H
#define HAVOK_RUNTIME_POOL_H

class c_havok_abstract_allocator;
struct s_physics_pool_statistics;

/* Free space covers only the current page, while the fraction in use covers the whole runtime pool. */
void __fastcall havok_runtime_pool_get_statistics(
	c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics);

#endif
