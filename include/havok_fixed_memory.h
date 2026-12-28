/* Reports on the three fixed pools of physics memory: the startup pool and the physical and scratch overflow pools.
   Each pool is a c_havok_fixed_memory, an allocator for a buffer of fixed size. Its class is in
   havok_memory_pools.h. The reports count live blocks and their bytes, excluding gaps and the entry table.
   The startup pool includes its buffer in the total. For both overflow pools the reported total is
   just the allocator header size in bytes. */

#ifndef HAVOK_FIXED_MEMORY_H
#define HAVOK_FIXED_MEMORY_H

class c_havok_fixed_memory;
class c_havok_abstract_allocator;

/* Both overflow reports count live blocks and their bytes, excluding gaps and the entry table.
   The physical pool uses the 20-byte record and the scratch pool uses the 16-byte record.
   havok_report_statistics uses header_size as the pool total, although both report only the allocator's size.
   The game formats that text without displaying it. */
struct s_fixed_memory_statistics
{
	long header_size;
	long allocated_size;
	long untouched_by_physical_pool_report;
	long allocation_count;
	long debug_size;
};

struct s_fixed_memory_statistics_16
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
void __fastcall fixed_memory_get_statistics(
	c_havok_fixed_memory *memory, s_fixed_memory_statistics *statistics);

/* Report the scratch pool in the shorter record. A null pool clears the whole report. */
void __fastcall fixed_memory_get_statistics_16(
	c_havok_fixed_memory *memory, s_fixed_memory_statistics_16 *statistics);

/* Report the startup pool's live blocks, allocated bytes and total size.
   The total includes the entire buffer. The startup pool must exist. */
void __fastcall havok_startup_pool_get_statistics(
	c_havok_abstract_allocator *memory, s_fixed_memory_statistics_16 *statistics);

#endif
