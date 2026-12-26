// @flags /O2 /GL- /GX
// The list agent destructor frees the child array only when the agent owns its storage.
// The compiler generates both destructors here. The ownership test is in
// s_havok_list_child_agents::~s_havok_list_child_agents in havok_shape_list_agent.h.

#include "havok_shape_list_agent.h"

// @retail 0x2ede70 destructor c_havok_shape_list_agent
// @retail 0x2ee070 deleting c_havok_shape_list_agent
