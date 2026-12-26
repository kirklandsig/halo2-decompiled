/* Comparing candidates for a physical memory allocation. */

#ifndef PHYSICAL_MEMORY_CANDIDATES_H
#define PHYSICAL_MEMORY_CANDIDATES_H

struct s_page_cache_allocator;
struct s_block_candidate_view;

bool __fastcall physical_memory_candidate_is_better(
	s_page_cache_allocator const *physical, s_block_candidate_view const *candidate, s_block_candidate_view const *best);

#endif
