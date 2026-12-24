// @flags /O2 /GL-
// Slot zero of the empty pair agent's virtual table at 0x41357c releases the sized allocation.

#include "empty_pair_agent.h"

// @retail 0x2f4380 deleting c_havok_empty_pair_agent
