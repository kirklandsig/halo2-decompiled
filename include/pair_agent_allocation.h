// Havok (third-party physics library): giving the memory of a pair agent, the object kept for two shapes that
// may touch, back to the allocator.

#ifndef PAIR_AGENT_ALLOCATION_H
#define PAIR_AGENT_ALLOCATION_H
#include "havok_referenced_objects.h"

// Gives a block back with the size it keeps and the usage tag 0x1a. operator delete calls it when the
// constructor of a pair agent fails.
struct s_havok_pair_agent_block;
void __cdecl havok_pair_agent_free_block(s_havok_pair_agent_block *block);


#endif
