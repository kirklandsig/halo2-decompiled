/* The fixed allocator packs blocks from the start of a buffer and their offset and size entries from the
   end. */

#ifndef HAVOK_FIXED_MEMORY_H
#define HAVOK_FIXED_MEMORY_H

class c_havok_fixed_memory;
struct s_fixed_memory_statistics;
struct s_fixed_memory_statistics_16;
class c_havok_abstract_allocator;
struct s_physics_pool_statistics;

void __fastcall fixed_memory_get_statistics(
	c_havok_fixed_memory *memory, s_fixed_memory_statistics *statistics);
void __fastcall fixed_memory_get_statistics_16(
	c_havok_fixed_memory *memory, s_fixed_memory_statistics_16 *statistics);

/* The startup report includes the full pool size and counts only live blocks toward allocated bytes. */
void __fastcall havok_startup_pool_get_statistics(
	c_havok_abstract_allocator *memory, s_fixed_memory_statistics_16 *statistics);

/* Free space covers only the current page, while the fraction in use covers the whole runtime pool. */
void __fastcall havok_runtime_pool_get_statistics(
	c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics);

#endif
