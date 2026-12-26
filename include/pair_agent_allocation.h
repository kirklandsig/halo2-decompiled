/* Havok returns the memory of a collision agent for a pair of shapes to the physics allocator. */

#ifndef PAIR_AGENT_ALLOCATION_H
#define PAIR_AGENT_ALLOCATION_H

#include "havok_referenced_objects.h"

struct s_havok_pair_agent_block;

/* If construction fails, operator delete returns the block using the size saved at allocation. */
void __cdecl havok_pair_agent_free_block(s_havok_pair_agent_block *block);

#endif
