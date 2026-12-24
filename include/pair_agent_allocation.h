#ifndef PAIR_AGENT_ALLOCATION_H
#define PAIR_AGENT_ALLOCATION_H
#include "reference_counted_2d88a0.h"

struct s_havok_pair_agent_block;
void __cdecl havok_pair_agent_free_block(s_havok_pair_agent_block *block);

// A failed pair construction returns the sized block to allocator tag 0x1a.
#define PAIR_AGENT_ALLOCATION() REFERENCED_NEW_WITH_RELEASE(0x1a, s_havok_pair_agent_block, havok_pair_agent_free_block)

#endif
