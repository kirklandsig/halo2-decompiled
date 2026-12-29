// @flags /O2 /Gr
// One way the page cache allocator chooses between two spans, runs of pages that it could free for a new block.
// It weighs the age of each span against its number of pages.

#include "layout_checks.h"
#include "physical_memory.h"
#include "physical_memory_candidates.h"

enum
{
	k_candidate_maximum_age = 300
};

#define k_candidate_age_margin 150

CHECK_SIZE(s_block_candidate, 0x10);

/* Returns true if candidate should replace best as the span to free. Each age is capped at 300 ticks. If the
   ages differ by more than 150 ticks, the older span wins. Otherwise the span with fewer pages wins.
   A tie keeps best. The pragmas keep this function out of line, as in the original. */
#pragma auto_inline(off)
// @retail 0x13d320
bool physical_memory_candidate_is_better(s_page_cache_allocator const *physical,
	s_block_candidate const *candidate, s_block_candidate const *best)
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
