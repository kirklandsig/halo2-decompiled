// @flags /O2 /GL- /GX
// The list agent destructor frees the child array only when the agent owns its storage.

#include "havok_shape_list_agent.h"

// @retail 0x2ede70 destructor c_havok_shape_list_agent
// @retail 0x2ee070 deleting c_havok_shape_list_agent
