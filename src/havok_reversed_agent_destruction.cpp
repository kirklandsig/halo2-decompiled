// @flags /O2 /GL- /GX
// The deleting destructor frees a bounded collision agent that handles pairs in reverse order.

#include "bounded_pair_queries.h"

// @retail 0x2fb8e0 deleting c_havok_reversed_bounded_agent
