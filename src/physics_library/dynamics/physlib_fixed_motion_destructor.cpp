// @flags /O2 /GL-
// The fixed motion destructor runs the base class cleanup. A stationary body adds
// no motion data that needs separate cleanup.
#include "physlib_motion_accessors.h"

// @retail 0x31a740 destructor c_physlib_fixed_motion
