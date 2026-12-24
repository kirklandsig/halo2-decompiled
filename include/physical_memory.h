/* The allocator behind the game's caches (src/physical_memory.cpp): it cuts a range of pages into blocks, and
   frees the blocks that were not used for the longest time to make room for new ones. The animation,
   geometry, texture and sound caches each own one, as do the vertex shaders, the decal vertices and the font
   pixels. It only keeps track of the pages; the memory itself belongs to the owner. */

#ifndef PHYSICAL_MEMORY_H
#define PHYSICAL_MEMORY_H

#include "base_definitions.h"
#include "data_array.h"

/* a block: its number of pages and its first page (offset), the handles of its neighbors in the list, which
   is in the order of the pages, and the allocator's clock when it was last used */
struct s_physical_block
{
	short salt;
	short unknown02;
	long pages;
	long offset;
	long next;
	long previous;
	long time;
};

/* the owner's callbacks for a block: it is about to be freed; whether it is busy and must stay; and its
   state, which the allocator stores but never asks for */
typedef void (__stdcall *physical_block_delete_proc)(long block_index);
typedef bool (__stdcall *physical_block_busy_proc)(long block_index);
typedef byte (__stdcall *physical_block_state_proc)(long block_index);

class c_data_allocator;

/* The allocator. The data array of its blocks follows it in memory.
   state: how two places for a new block are compared (physical_memory_allocator_reserve), 0 to 2.
   page_shift: the size of a page as a power of two.
   time: the clock, which advances once a frame.
   limits: for each minimum age, the smallest number of pages that could not be found in this frame. */
struct s_physical_object
{
	void set_page_count(long pages);
	void block_delete(long handle);

	char name[0x20];
	physical_block_delete_proc delete_proc;
	physical_block_busy_proc busy_proc;
	physical_block_state_proc state_proc;
	long state;
	long page_count;
	long page_shift;
	long time;
	long first;
	long last;
	long limits[8];
	s_record_pool *blocks;
	dword signature;
	c_data_allocator *allocator;
};

void physical_memory_allocator_setup(s_physical_object *manager, const char *name, long page_count, long page_shift, long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc, physical_block_state_proc state_proc, c_data_allocator *allocator);

/* allocates an allocator with room for its blocks' data array, and builds it */
inline s_physical_object *physical_memory_new(const char *name, long page_count, long page_shift, long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc, physical_block_state_proc state_proc, c_data_allocator *allocator)
{
	s_physical_object *physical = (s_physical_object *)allocator->allocate(sizeof(s_physical_object) + sizeof(s_record_pool) + maximum_count * sizeof(s_physical_block) + ((maximum_count + 31) >> 5) * 4);

	physical_memory_allocator_setup(physical, name, page_count, page_shift, maximum_count, delete_proc, busy_proc, state_proc, allocator);
	return physical;
}

/* the pages of the blocks that are busy or were used within the last age ticks of the clock */
long physical_memory_used_pages(s_physical_object *physical, long age);

/* gets a block for size bytes, or NONE; blocks used within the last type ticks of the clock stay */
long __stdcall physical_memory_allocator_reserve(s_physical_object *physical, long size, long type);

/* restarts the clock when it has reached its end, and keeps the ages of the blocks */
void physical_memory_reset_time(s_physical_object *physical);

/* frees every block */
void physical_memory_flush(s_physical_object *physical);

/* starts a new frame: the clock advances and the limits are lifted */
inline void physical_memory_new_frame(s_physical_object *physical)
{
	if (physical->time == 0x7fffffff)
	{
		physical_memory_reset_time(physical);
	}
	else
	{
		physical->time++;
	}
	physical->limits[0] = 0x7fffffff;
	physical->limits[1] = 0x7fffffff;
	physical->limits[2] = 0x7fffffff;
	physical->limits[3] = 0x7fffffff;
	physical->limits[4] = 0x7fffffff;
	physical->limits[5] = 0x7fffffff;
	physical->limits[6] = 0x7fffffff;
	physical->limits[7] = 0x7fffffff;
}

#endif
