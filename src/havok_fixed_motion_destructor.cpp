// @flags /O2 /GL-
// Havok (third-party physics library): the destructor of an object that adds
// nothing to destroy to the reference-counted base (0x31a710 calls it).
#include "havok_motion_accessors.h"

// @retail 0x31a740 destructor c_havok_fixed_motion
