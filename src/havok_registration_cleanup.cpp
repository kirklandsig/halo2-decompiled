// @flags /O2 /GL-
// The collision dispatcher holds a list of handlers registered for ordered pairs of shape types.
// The list's destructor in havok_agent_table.h releases the array only if the list owns its storage.

#include "havok_agent_table.h"
// @retail 0x2e5fa0 destructor s_havok_agent_registration_list
