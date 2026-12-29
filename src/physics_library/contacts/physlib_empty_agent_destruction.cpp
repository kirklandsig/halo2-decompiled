// @flags /O2 /GL-
// Slot zero of the empty pair agent's virtual table at 0x41357c is its deleting destructor.
// When asked to free storage, it uses the allocation size recorded in the agent.

#include "empty_pair_agent.h"

// @retail 0x2f4380 deleting c_physlib_empty_pair_agent
