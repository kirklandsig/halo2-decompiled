/* How a page cache chooses between two spans of pages it could free for a new block. */

#ifndef PHYSICAL_MEMORY_CANDIDATES_H
#define PHYSICAL_MEMORY_CANDIDATES_H

struct s_page_cache_allocator;
struct s_block_candidate_view;

/* Measures age from the most recent use in each span, capped at 300 cache ticks.
   If ages differ by more than 150 ticks the older span wins. Otherwise candidate must be smaller. */
bool __fastcall physical_memory_candidate_is_better(
	s_page_cache_allocator const *physical,
	s_block_candidate_view const *candidate, s_block_candidate_view const *best);

#endif
