// @flags /O2 /Gr
#include "base_definitions.h"

#include "network_lifecycle.h"

/* the network lifecycle object: constructed at startup by its dynamic
   initializer (0x376a50) and taken apart by the destructor registered with
   _atexit (0x379720) */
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
