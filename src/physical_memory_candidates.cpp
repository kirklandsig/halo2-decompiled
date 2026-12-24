// @flags /O2 /Gr
/* One of the ways in which the allocator of the caches (physical_memory.h) chooses between two places for a
   new block. */

#include "base_definitions.h"
#include "physical_memory.h"

/* s_block_candidate of physical_memory.cpp, as read here: the allocator's clock when the blocks in the place
   were last used, and its pages */
struct s_physical_block_view
{
	byte unknown00[4];
	dword time;
	byte unknown08[4];
	long pages;
};

/* Whether place a is a better choice than place b: the one whose last use is more than 150 ticks older, else
   the smaller one. Ages above 300 ticks count as 300. The pragmas keep the function out of line, to match the
   original's code. */
#pragma auto_inline(off)
// @retail 0x13d320
bool physical_memory_candidate_is_better(s_physical_object const *physical, s_physical_block_view const *a, s_physical_block_view const *b)
{
	bool result = false;
	dword age_a = physical->time - a->time;
	if (age_a > 300)
	{
		age_a = 300;
	}
	dword age_b = physical->time - b->time;
	if (age_b > 300)
	{
		age_b = 300;
	}

	if ((long)(age_a + 150) < (long)age_b)
	{
		return false;
	}
	if ((long)age_a > (long)(age_b + 150) || a->pages < b->pages)
	{
		result = true;
	}
	return result;
}
#pragma auto_inline(on)
