/* Fixed pool reports count live blocks and their bytes, excluding gaps and the entry table.
   For both overflow pools the reported total is just the allocator header size in bytes. */

#ifndef HAVOK_FIXED_MEMORY_H
#define HAVOK_FIXED_MEMORY_H

class c_havok_fixed_memory;
struct s_fixed_memory_statistics;
struct s_fixed_memory_statistics_16;
class c_havok_abstract_allocator;

/* Report the physical overflow pool, leaving the word at offset 8 untouched.
   A null pool clears the whole report. */
void __fastcall fixed_memory_get_statistics(
	c_havok_fixed_memory *memory, s_fixed_memory_statistics *statistics);

/* Report the scratch pool in the shorter record. A null pool clears the whole report. */
void __fastcall fixed_memory_get_statistics_16(
	c_havok_fixed_memory *memory, s_fixed_memory_statistics_16 *statistics);

/* The startup pool must exist. Its header size includes the entire buffer. */
void __fastcall havok_startup_pool_get_statistics(
	c_havok_abstract_allocator *memory, s_fixed_memory_statistics_16 *statistics);

#endif
