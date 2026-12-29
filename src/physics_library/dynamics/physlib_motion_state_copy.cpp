// @flags /O2 /GL-
// Two operations on a rigid body's motion, the object that holds its pose, velocities, mass and damping.
// snapshot_into copies the state into another motion when the body changes its kind of motion.
// store_transform places the body directly from a new transform.
#include "motion_dispatch.h"
#include "physlib_query_transform.h"
#include "physlib_quaternions.h"

// Copies the orientation, linear and angular velocities, sweep and body transform.
// The sweep records the previous and current centers, angular travel and step fraction.
// These nine vectors at offsets 0x30 through 0xb0 leave the destination's mass and damping unchanged.
// @retail 0x319950
void c_motion_dispatch::snapshot_into(c_motion_dispatch *destination) const
{
	destination->state.vectors[0] = state.vectors[0];
	destination->state.vectors[1] = state.vectors[1];
	destination->state.vectors[2] = state.vectors[2];
	destination->state.vectors[3] = state.vectors[3];
	destination->state.vectors[4] = state.vectors[4];
	destination->state.vectors[5] = state.vectors[5];
	destination->state.vectors[6] = state.vectors[6];
	destination->state.vectors[7] = state.vectors[7];
	destination->state.vectors[8] = state.vectors[8];
}

// Convert the rotation matrix to the motion's orientation quaternion.
// The quaternion occupies one vector, just like the rotation helper's quaternion.
inline void c_motion_orientation::set(s_physlib_rotation const &matrix)
{
	((c_component_rotation *)this)->set(matrix);
}

// Transform the local point into world coordinates.
// The motion's point occupies one vector, just like the transform helper's point.
inline void c_motion_point::transform(void const *matrix, __m128 const *point)
{
	((c_transformed_point *)this)->transform(matrix, point);
}

inline void c_motion_transform::copy_from(c_query_transform const &other)
{
	axes[0] = other.axes[0];
	axes[1] = other.axes[1];
	axes[2] = other.axes[2];
	position = other.position;
}

// Store the supplied transform and use it to update the orientation and world center of mass.
// Add one million to the angular sweep distance and reset the sweep fraction.
// A pair of convex shapes subtracts the sweep distance from its saved gap. The million normally uses up
// the gap. The pair searches again if no positive gap remains (physlib_convex_query_cached_contact
// in physlib_convex_pair.h).
// @retail 0x3199c0
void c_motion_dispatch::store_transform(c_query_transform const *given_transform)
{
	angular_sweep_distance += k_physlib_direct_sweep_increment;
	transform.copy_from(*given_transform);
	// The three rotation columns come first. The world center stores the sweep fraction in its fourth lane.
	rotation.set(*(s_physlib_rotation const *)given_transform);
	point_in_world.transform(&transform, &local_point);
	// The original clears the fraction with a 32-bit integer store.
	*(long *)&sweep_fraction = 0;
}
