// @flags /O2 /GL-
// Scaled sphere motion passes the starting position and orientation to the sphere motion constructor.
// Only the virtual table changes.

#include "sphere_motion.h"

// @retail 0x311920
c_havok_scaled_sphere_motion::c_havok_scaled_sphere_motion(void const *a, void const *b) : c_havok_sphere_motion(a, b)
{
}
