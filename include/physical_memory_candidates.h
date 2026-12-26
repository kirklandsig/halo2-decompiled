/* How a page cache chooses between two spans of pages it could free for a new block. */

#ifndef PHYSICAL_MEMORY_CANDIDATES_H
#define PHYSICAL_MEMORY_CANDIDATES_H

#include "base_definitions.h"

struct s_page_cache_allocator;

/* A span: a run of pages that could make room for a new block.
   offset is the first page of the span. previous is the block to insert after, or NONE to insert
   at the head. A gap can separate that block from offset. The span's time is the most recent use
   of any block in it, or zero for free space. */
struct s_block_candidate
{
	long previous;
	dword time;
	long offset;
	long pages;
};

/* Returns true if candidate should replace best as the span to free. The age of a span counts from the most
   recent use in it and is capped at 300 cache ticks. If the ages differ by more than 150 ticks, the older
   span wins. Otherwise candidate wins only if it has fewer pages. */
bool __fastcall physical_memory_candidate_is_better(
	s_page_cache_allocator const *physical,
	s_block_candidate const *candidate, s_block_candidate const *best);

#endif
