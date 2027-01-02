/* The physics library returns the memory of a collision agent for a pair of shapes to the physics allocator. */

#ifndef PAIR_AGENT_ALLOCATION_H
#define PAIR_AGENT_ALLOCATION_H

#include "physlib_referenced_objects.h"

struct s_physlib_block_header;

/* Returns the pair agent's block to the physics allocator using the size saved at allocation.
   The pair agent's operator delete uses the same size and allocation tag. */
void __cdecl physlib_pair_agent_free_block(s_physlib_block_header *block);

#endif
