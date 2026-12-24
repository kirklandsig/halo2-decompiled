// @flags /O2 /GL-
// Havok (third-party physics library): a rigid motion's step: the velocities
// kept, the position moved by the linear velocity, the rotation turned by the
// angular velocity (the angle turned kept in the old position's last lane)
// and normalized, and the transform rebuilt from them.
#include "sphere_motion.h"

extern __declspec(align(16)) const unsigned long g_415120[4] = {0xffffffff, 0xffffffff, 0xffffffff, 0};

// @retail 0x319f70
void c_havok_sphere_motion::integrate(lane_a_motion_step const *step)
{
	step_319f70(step);
}
