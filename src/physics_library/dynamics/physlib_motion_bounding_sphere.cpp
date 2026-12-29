// @flags /O2 /GL-
// Computes a motion's sweep radius, the distance from the center of mass used to estimate how far
// a rotation carries the body. The radius encloses the shape's local bounding box even when the center
// of mass lies away from the center of the box.
// The constructor of the sphere motion is here too. That motion has the same inertia about every axis.
#include <xmmintrin.h>
#include "sphere_motion.h"
#include "physlib_body_motion_entity.h"

extern __declspec(align(16)) const float g_physlib_identity_transform[16] = {
	1.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 1.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 1.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 1.0f,
};

struct s_physlib_shape_bounds_transform;

struct s_physlib_local_shape_bounds
{
	__m128 minimum;
	__m128 maximum;
};

class c_physlib_shape_bounds_source
{
public:
	// The first five entries hold the places of the functions that every c_physlib_object_base has.
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
	// Writes the shape's bounding box after the transform. The tolerance expands the box.
	virtual void bounds(s_physlib_shape_bounds_transform const *transform, float tolerance, s_physlib_local_shape_bounds *out) const {}
};

// The part of c_motion_fields that this calculation needs: the sweep radius and the local center of mass.
struct s_physlib_motion_sphere
{
	char unknown0[0xc];
	float radius;
	char unknown10[0x10];
	__m128 centre;
};

inline __m128 physlib_vector_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

inline float physlib_vector_xyz_length(__m128 const &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	float result;
	_mm_store_ss(&result, _mm_sqrt_ss(_mm_add_ss(
		_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares))));
	return result;
}

// Sets the radius of a sphere around the body's center of mass that encloses the shape's local box.
// Half the diagonal reaches every corner from the box center. Add the offset to the motion center.
// @retail 0x3117b0
void c_physlib_motion_radius_calculator::physlib_motion_compute_bounding_radius()
{
	s_physlib_local_shape_bounds box;
	// The identity transform gives the box in the shape's own coordinates.
	shape->bounds((s_physlib_shape_bounds_transform const *)g_physlib_identity_transform, 0.0f, &box);
	s_physlib_motion_sphere *sphere = motion;
	float const diagonal = physlib_vector_xyz_length(_mm_sub_ps(box.maximum, box.minimum));
	__m128 const box_centre = _mm_mul_ps(physlib_vector_broadcast_scalar(0.5f), _mm_add_ps(box.minimum, box.maximum));
	sphere->radius = diagonal * 0.5f + physlib_vector_xyz_length(_mm_sub_ps(box_centre, sphere->centre));
}

// Initializes the sphere motion at rest at the given pose.
// The four vector constructors clear the accumulated force, torque and both saved velocities.
// @retail 0x311890
c_physlib_sphere_motion::c_physlib_sphere_motion(void const *position, void const *orientation) : c_motion_dispatch(position, orientation)
{
}
