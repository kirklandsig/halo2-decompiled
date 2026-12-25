// @flags /O2 /GL-
// Startup constructs one empty agent in static storage. Shape pairs excluded by a collision
// filter share this agent.

#include "empty_pair_agent.h"
#include <stddef.h>
#include "havok_empty_agent_singleton.h"

typedef char assert_empty_agent_size[(sizeof(s_havok_empty_agent_storage) == 0xc &&
	offsetof(c_havok_empty_pair_agent, contact_manager) == 8) ? 1 : -1];
s_havok_empty_agent_storage g_havok_empty_pair_agent;

// @retail 0x301a40
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent()
{
    return &g_havok_empty_pair_agent;
}
