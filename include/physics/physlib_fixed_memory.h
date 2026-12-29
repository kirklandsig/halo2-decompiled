/* Reports on the three fixed pools of physics memory: the startup pool and the physical and scratch overflow pools.
   Each pool is a c_physlib_fixed_memory, an allocator for a buffer of fixed size. Its class is in
   physlib_memory_pools.h. The reports count live blocks and their bytes, excluding gaps and the entry table.
   The startup pool includes its buffer in the total. For both overflow pools the reported total is
   just the allocator header size in bytes. */

#ifndef PHYSLIB_FIXED_MEMORY_H
#define PHYSLIB_FIXED_MEMORY_H

class c_physlib_fixed_memory;
class c_physlib_abstract_allocator;

/* The report on the physical overflow pool. It occupies 20 bytes. The scratch pool report occupies 16 bytes.
   Sizes are in bytes.
   physlib_report_statistics gives header_size as the pool's total, although it is only the allocator's size.
   The game formats that text without displaying it. */
struct s_physlib_physical_pool_statistics
{
	long header_size;
	long allocated_size;
	long untouched_by_physical_pool_report;
	long allocation_count;
	long debug_size;
};

/* The report on the scratch pool or the startup pool. It has the same numbers without the untouched one. */
struct s_physlib_fixed_pool_statistics
{
	union
	{
		long header_size; // Scratch pool.
		long total_size; // Startup pool, including its buffer.
	};
	long allocated_size;
	long allocation_count;
	long debug_size;
};

/* Report the physical overflow pool, leaving the word at offset 8 untouched.
   A null pool clears the whole report. */
void __fastcall physlib_physical_pool_get_statistics(
	c_physlib_fixed_memory *memory, s_physlib_physical_pool_statistics *statistics);

/* Report the scratch overflow pool. A null pool clears the whole report. */
void __fastcall physlib_scratch_pool_get_statistics(
	c_physlib_fixed_memory *memory, s_physlib_fixed_pool_statistics *statistics);

/* Report the startup pool's live blocks, allocated bytes and total size.
   The total includes the entire buffer. The startup pool must exist. */
void __fastcall physlib_startup_pool_get_statistics(
	c_physlib_abstract_allocator *memory, s_physlib_fixed_pool_statistics *statistics);

#endif
