// @flags /O2 /GL-
// Havok (third-party physics library): a bounding sphere's radius grown to
// take in a shape's box: half the box's diagonal plus the distance from the
// sphere's centre to the box's centre.
#include <xmmintrin.h>
#include "sphere_motion.h"

// the identity transform: three unit axes and a zero position
#define g_havok_identity g_havok_identity_transform
extern __declspec(align(16)) const float g_havok_identity_transform[16] = {
	1.0f, 0.0f, 0.0f, 0.0f,
	0.0f, 1.0f, 0.0f, 0.0f,
	0.0f, 0.0f, 1.0f, 0.0f,
	0.0f, 0.0f, 0.0f, 1.0f,
};

struct s_havok_shape_bounds_transform;

// a box given by its two corners
struct s_havok_local_shape_bounds
{
	__m128 minimum;
	__m128 maximum;
};

class c_havok_shape_bounds_source
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// the shape's bounds under a transform, widened by a tolerance
	virtual void bounds(s_havok_shape_bounds_transform const *transform, float tolerance, s_havok_local_shape_bounds *out) const {}
};

struct s_havok_motion_sphere
{
	char unknown0[0xc];
	float radius;
	char unknown10[0x10];
	__m128 centre;
};

class c_havok_motion_radius_calculator
{
public:
	char unknown0[0xc];
	c_havok_shape_bounds_source *shape;
	char unknown10[0x2c];
	s_havok_motion_sphere *bound;

	void havok_motion_compute_bounding_radius();
};

// a vector's four terms set to one value
inline __m128 havok_vector_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// the length of a vector's first three terms
inline float havok_vector_xyz_length(__m128 const &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	float result;
	_mm_store_ss(&result, _mm_sqrt_ss(_mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares))));
	return result;
}

// Sets the radius to half the shape box diagonal plus the distance from the box center to the motion center.
// @retail 0x3117b0
void c_havok_motion_radius_calculator::havok_motion_compute_bounding_radius()
{
	s_havok_local_shape_bounds box;
	shape->bounds((s_havok_shape_bounds_transform const *)g_havok_identity, 0.0f, &box);
	s_havok_motion_sphere *sphere = bound;
	float const diagonal = havok_vector_xyz_length(_mm_sub_ps(box.maximum, box.minimum));
	__m128 const box_centre = _mm_mul_ps(havok_vector_broadcast_scalar(0.5f), _mm_add_ps(box.minimum, box.maximum));
	sphere->radius = diagonal * 0.5f + havok_vector_xyz_length(_mm_sub_ps(box_centre, sphere->centre));
}

// builds the object on the one 0x3114d0 builds, with its own sixteen words
// cleared by their constructors
// @retail 0x311890
c_havok_sphere_motion::c_havok_sphere_motion(void const *a, void const *b) : c_motion_dispatch(a, b)
{
}
