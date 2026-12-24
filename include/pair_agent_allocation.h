#ifndef PAIR_AGENT_ALLOCATION_H
#define PAIR_AGENT_ALLOCATION_H
#include "reference_counted_2d88a0.h"

// A failed pair construction returns this block to allocator tag 0x1a.
struct s_havok_pair_agent_block;
void __cdecl havok_pair_agent_free_block(s_havok_pair_agent_block *block);


#endif
