// @flags /O2 /Gr
/* One of the ways in which the allocator of the caches (physical_memory.h) chooses between two places for a
   new block. */

#include "base_definitions.h"
#include "physical_memory.h"
#include "physical_memory_candidates.h"

enum
{
	k_candidate_maximum_age = 300
};

#define k_candidate_age_margin 150

/* This view of s_block_candidate reads the most recent use of any block in the span and its page count. */
struct s_block_candidate_view
{
	byte unknown00[4];
	dword time;
	byte unknown08[4];
	long pages;
};

/* Caps each age at 300 ticks. If the ages differ by more than 150 ticks, the older span wins.
   Otherwise candidate wins only if it has fewer pages. The pragmas keep this function out of line to match
   the original's code. */
#pragma auto_inline(off)
// @retail 0x13d320
bool physical_memory_candidate_is_better(s_page_cache_allocator const *physical, s_block_candidate_view const *candidate, s_block_candidate_view const *best)
{
	bool result = false;
	dword candidate_age = physical->time - candidate->time;
	if (candidate_age > k_candidate_maximum_age)
	{
		candidate_age = k_candidate_maximum_age;
	}
	dword best_age = physical->time - best->time;
	if (best_age > k_candidate_maximum_age)
	{
		best_age = k_candidate_maximum_age;
	}

	if ((long)(candidate_age + k_candidate_age_margin) < (long)best_age)
	{
		return false;
	}
	if ((long)candidate_age > (long)(best_age + k_candidate_age_margin) || candidate->pages < best->pages)
	{
		result = true;
	}
	return result;
}
#pragma auto_inline(on)
