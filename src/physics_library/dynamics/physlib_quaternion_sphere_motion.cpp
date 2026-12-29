// @flags /O2 /GL-
// Scaled sphere motion passes the starting position and orientation to the sphere motion constructor.
// Only the virtual table changes.

#include "sphere_motion.h"

// @retail 0x311920
c_physlib_scaled_sphere_motion::c_physlib_scaled_sphere_motion(void const *position, void const *orientation) : c_physlib_sphere_motion(position, orientation)
{
}
