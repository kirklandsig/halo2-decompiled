// @flags /O2 /GL-
// A snapshot of a stationary body preserves the motion vectors at offsets 0x30 through 0xb0
// except for the linear and angular velocities, which are always zero.
#include "havok_motion_accessors.h"

// @retail 0x31a7f0
void c_havok_fixed_motion::snapshot_into(c_motion_dispatch *out) const
{
	out->vectors[0] = vectors[0];
	out->vectors[1] = _mm_setzero_ps();
	out->vectors[2] = _mm_setzero_ps();
	out->vectors[3] = vectors[3];
	out->vectors[4] = vectors[4];
	out->vectors[5] = vectors[5];
	out->vectors[6] = vectors[6];
	out->vectors[7] = vectors[7];
	out->vectors[8] = vectors[8];
}
