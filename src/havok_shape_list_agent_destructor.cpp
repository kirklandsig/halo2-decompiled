// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys the list of child objects kept
// for a pair of shapes (c_havok_shape_list_agent), releasing its array's storage unless the
// array does not own it. Retail's table 0x412c08 holds the deleting destructor.
#include "havok_shape_list_agent.h"

// @retail 0x2ede70 destructor c_havok_shape_list_agent
// @retail 0x2ee070 deleting c_havok_shape_list_agent
