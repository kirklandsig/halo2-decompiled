#ifndef PAIR_AGENT_ALLOCATION_H
#define PAIR_AGENT_ALLOCATION_H
#include "reference_counted_2d88a0.h"

struct s_2dae10;
void __cdecl function_2dae10(s_2dae10 *block);

// A failed pair construction returns the sized block to allocator tag 0x1a.
#define PAIR_AGENT_ALLOCATION() REFERENCED_NEW_WITH_RELEASE(0x1a, s_2dae10, function_2dae10)

#endif
