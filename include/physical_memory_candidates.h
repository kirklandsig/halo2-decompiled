/* Comparing candidates for a physical memory allocation. */

#ifndef PHYSICAL_MEMORY_CANDIDATES_H
#define PHYSICAL_MEMORY_CANDIDATES_H

struct s_physical_object;
struct s_physical_block_view;

bool __fastcall physical_memory_candidate_is_better(
	s_physical_object const *physical, s_physical_block_view const *a, s_physical_block_view const *b);

#endif
