// @flags /O2 /Gr
/* One of the ways in which the allocator of the caches (physical_memory.h) chooses between two places for a
   new block. */

#include "base_definitions.h"
#include "physical_memory.h"
#include "physical_memory_candidates.h"

/* This view of s_block_candidate reads the most recent use of any block in the span and its page count. */
struct s_block_candidate_view
{
	byte unknown00[4];
	dword time;
	byte unknown08[4];
	long pages;
};

/* Caps each age at 300 ticks. If the ages differ by more than 150 ticks, the older span wins.
   Otherwise a wins only if it has fewer pages. The pragmas keep this function out of line to match
   the original's code. */
#pragma auto_inline(off)
// @retail 0x13d320
bool physical_memory_candidate_is_better(s_page_cache_allocator const *physical, s_block_candidate_view const *a, s_block_candidate_view const *b)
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
