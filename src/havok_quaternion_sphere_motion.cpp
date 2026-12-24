// @flags /O2 /GL-
// Havok (third-party physics library): an object built on another, adding
// only its own table.
#include "sphere_motion.h"

// Advances the pose from scaled solver velocities and uses the quaternion to update the body position.
// @retail 0x311920
c_havok_scaled_sphere_motion::c_havok_scaled_sphere_motion(void const *a, void const *b) : c_havok_sphere_motion(a, b)
{
}
