// @flags /O2 /GL-
// Havok (third-party physics library): the deleting destructor of an object
// that adds nothing to destroy to the reference-counted base, giving its block
// back with tag 0x29. Retail calls the destructor out of line (0x31a740, the
// compiler's, in src/havok_fixed_motion_destructor.cpp) rather than inlining it, as it is
// only declared here.
#include "havok_motion_accessors.h"

// @retail 0x31a710 deleting c_havok_fixed_motion
