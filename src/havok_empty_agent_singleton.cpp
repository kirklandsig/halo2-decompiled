// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.

#include "empty_pair_agent.h"
#include <stddef.h>

// Startup at 0x379060 constructs the sentinel returned by this getter.
typedef char assert_empty_agent_size[(sizeof(s_havok_empty_agent_storage) == 0xc &&
	offsetof(c_havok_empty_pair_agent, contact_manager) == 8) ? 1 : -1];
s_havok_empty_agent_storage g_havok_empty_pair_agent;

// Returns the shared empty agent used when a collision filter excludes a shape pair.
// @retail 0x301a40
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent()
{
    return &g_havok_empty_pair_agent;
}
