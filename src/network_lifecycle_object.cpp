// @flags /O2 /Gr
/* The game constructs one shared network object at startup and registers its destructor for exit.
   Its members handle the setup and cleanup of the link, sessions and simulation world. */

#include "base_definitions.h"

#include "network_lifecycle.h"

c_lifecycle_network g_network_runtime_objects;

__forceinline s_network_observer::~s_network_observer()
{
}

// @retail 0x816f0
c_lifecycle_network::~c_lifecycle_network()
{
}

// @retail 0x815e0
c_lifecycle_network::c_lifecycle_network()
{
}
