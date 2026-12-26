/* Havok returns the memory of a collision agent for a pair of shapes to the physics allocator. */

#ifndef PAIR_AGENT_ALLOCATION_H
#define PAIR_AGENT_ALLOCATION_H

#include "havok_referenced_objects.h"

struct s_havok_block_header;

/* Returns the pair agent's block to the physics allocator using the size saved at allocation.
   The agent's operator delete calls this function if construction fails. */
void __cdecl havok_pair_agent_free_block(s_havok_block_header *block);

#endif
