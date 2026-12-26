// @flags /O2 /GL-
// A rigid body can copy its motion state to another body or update it from a new transform.
#include "motion_dispatch.h"

// The nine vectors at offsets 0x30 through 0xb0 leave the destination's mass and damping unchanged.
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

struct hkRotation;

// The four components hold the quaternion derived from the rotation matrix.
class c_component_rotation
{
public:
	__m128 value;
	void set(hkRotation const &rotation);
};

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};

inline void c_motion_orientation::set(hkRotation const &matrix)
{
	((c_component_rotation *)this)->set(matrix);
}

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

// Applying a transform adds one million to the angular sweep distance and resets the sweep fraction.
// The new orientation and world centre of mass both come from the supplied transform.
// @retail 0x3199c0
void c_motion_dispatch::store_transform(c_query_transform const *given_transform)
{
	angular_sweep_distance += k_havok_direct_sweep_increment;
	transform.copy_from(*given_transform);
	rotation.set(*(hkRotation const *)given_transform);
	point_in_world.transform(&transform, &local_point);
	((long *)&point_in_world.value)[3] = 0;
}
