// @flags /O2 /Ob1 /GL-
// Joint descriptions carry settings between stored data and live constraints.
// Joint constraints also report the solver storage they need. The type registry's callbacks
// begin at physlib_ball_socket_export. The motion deactivator tests whether a body can sleep
// under strict or relaxed limits. Both tests, starting at physlib_body_can_sleep_strict,
// use the squared shape radius from update_radius_squared.
#include "physlib_joint_types.h"
#include "physlib_components.h"
#include "physlib_matrix_compare.h"
#include "physlib_motion_deactivator.h"
#include "layout_checks.h"
#include <float.h>
#include <math.h>
#include "physlib_joint_and_deactivator_settings.h"

CHECK_SIZE(s_physlib_spring_description, 0x40);
CHECK_SIZE(s_physlib_ball_socket_description, 0x30);
CHECK_SIZE(s_physlib_prismatic_description, 0xa0);
CHECK_SIZE(s_physlib_deactivation_settings, 0x14);
CHECK_SIZE(c_physlib_motion_deactivator, 0x60);
CHECK_OFFSET(c_physlib_motion_deactivator, strict_distance_limit, 0x50);
CHECK_OFFSET(c_physlib_ball_socket, results, 0x40);
CHECK_OFFSET(c_physlib_spring, results, 0x44);
CHECK_OFFSET(c_physlib_prismatic, results, 0xac);

enum
{
	// The solver storage of each joint. The terms are the vectors in its rows. A linear row takes 0x30 bytes
	// and an angular row takes 0x20. The operations tell the solver how to use the rows. They take a 24-byte header
	// and one operation for each row. A ball and socket joint has three linear rows and a spring has one.
	// A slider has three angular rows and four linear rows. Two of the linear rows hold it on its axis,
	// one limits its travel and one is for friction.
	k_ball_socket_operation_bytes = 0x24,
	k_ball_socket_term_bytes = 0x90,
	k_spring_operation_bytes = 0x1c,
	k_spring_term_bytes = 0x30,
	k_prismatic_operation_bytes = 0x40,
	k_prismatic_term_bytes = 0x120,
	k_physlib_transform_float_count = 16
};

#define k_prismatic_axis_tolerance 1.0e-5f
#define k_shuffle_swap_halves 0x4e
#define k_shuffle_swap_adjacent 0xb1

// Initializes a prismatic joint (slider) description with identity relative rotation and no friction.
// The caller must supply perpendicular unit directions on body B before the joint can pass validation.
// The aligned stores clear all vectors before setting the identity frame to match the original's code.
// @retail 0x314bb0
s_physlib_prismatic_description::s_physlib_prismatic_description()
{
	_mm_store_ps(pivot_a.m128_f32, _mm_setzero_ps());
	_mm_store_ps(pivot_b.m128_f32, _mm_setzero_ps());
	_mm_store_ps(axis_a.m128_f32, _mm_setzero_ps());
	_mm_store_ps(axis_b.m128_f32, _mm_setzero_ps());
	_mm_store_ps(perpendicular_b.m128_f32, _mm_setzero_ps());
	_mm_store_ps(relative_rotation[0].m128_f32, _mm_setzero_ps());
	_mm_store_ps(relative_rotation[1].m128_f32, _mm_setzero_ps());
	_mm_store_ps(relative_rotation[2].m128_f32, _mm_setzero_ps());
	relative_rotation[0].m128_f32[0] = 1.0f;
	relative_rotation[1].m128_f32[1] = 1.0f;
	relative_rotation[2].m128_f32[2] = 1.0f;
	minimum = -FLT_MAX;
	maximum = FLT_MAX;
	friction = 0.0f;
}

// Copies the bodies, priority and both pivot points into the ball and socket description.
// @retail 0x3141c0
void c_physlib_ball_socket::export_description(s_physlib_ball_socket_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
}

// Restores priority and both pivot points without changing the attached bodies.
// @retail 0x3142f0
void c_physlib_ball_socket::import_description(s_physlib_ball_socket_description const *description)
{
	import_base(description);
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
}

// Returns the ball and socket joint's solver results.
// @retail 0x3141b0
s_physlib_solver_result *c_physlib_ball_socket::runtime()
{
	return results;
}

// Reports the solver storage and result count for the ball and socket joint.
// @retail 0x3141f0
void c_physlib_ball_socket::info(s_physlib_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_ball_socket_operation_bytes;
	output->term_bytes = k_ball_socket_term_bytes;
	output->result_count = k_physlib_ball_socket_results;
}

// Copies the bodies, priority, pivots and rest length into the spring description.
// @retail 0x314980
void c_physlib_spring::export_description(s_physlib_spring_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->rest_length = rest_length;
}

// Restores the spring settings while keeping the attached bodies.
// @retail 0x314b50
void c_physlib_spring::import_description(s_physlib_spring_description const *description)
{
	import_base(description);
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
	rest_length = description->rest_length;
}

// Returns the spring's solver results.
// @retail 0x314950
s_physlib_solver_result *c_physlib_spring::runtime()
{
	return results;
}

// Returns true if the spring's rest length is strictly positive.
// @retail 0x314960
s_physlib_bool_result c_physlib_spring::valid() const
{
	if (rest_length <= 0.0f)
		return false;
	return true;
}

// Reports the solver storage and result count for the spring.
// @retail 0x3149b0
void c_physlib_spring::info(s_physlib_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_spring_operation_bytes;
	output->term_bytes = k_spring_term_bytes;
	output->result_count = k_physlib_spring_results;
}

// Copies the slider settings into the joint and checks them.
// The aligned stores preserve the original's copy order before validation.
// The joint keeps the imported settings even if validation fails.
// @retail 0x314cd0
void c_physlib_prismatic::import_fields(s_physlib_prismatic_description const *description)
{
	_mm_store_ps(pivot_a.m128_f32, description->pivot_a);
	_mm_store_ps(pivot_b.m128_f32, description->pivot_b);
	_mm_store_ps(axis_a.m128_f32, description->axis_a);
	_mm_store_ps(axis_b.m128_f32, description->axis_b);
	minimum = description->minimum;
	maximum = description->maximum;
	_mm_store_ps(perpendicular_b.m128_f32, description->perpendicular_b);
	_mm_store_ps(relative_rotation[0].m128_f32, description->relative_rotation[0]);
	_mm_store_ps(relative_rotation[1].m128_f32, description->relative_rotation[1]);
	_mm_store_ps(relative_rotation[2].m128_f32, description->relative_rotation[2]);
	friction = description->friction;
	valid();
}

// Copies the bodies, priority, pivots, axes, travel limits, relative rotation and friction into the slider description.
// @retail 0x314d50
void c_physlib_prismatic::export_description(s_physlib_prismatic_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->axis_a = axis_a;
	description->axis_b = axis_b;
	description->minimum = minimum;
	description->maximum = maximum;
	description->perpendicular_b = perpendicular_b;
	description->relative_rotation[0] = relative_rotation[0];
	description->relative_rotation[1] = relative_rotation[1];
	description->relative_rotation[2] = relative_rotation[2];
	description->friction = friction;
}

// Restores priority and slider settings without replacing the bodies.
// @retail 0x314fa0
void c_physlib_prismatic::import_description(s_physlib_prismatic_description const *description)
{
	import_base(description);
	import_fields(description);
}

// Returns the slider's solver results.
// @retail 0x314cc0
s_physlib_solver_result *c_physlib_prismatic::runtime()
{
	return results;
}

// Reports the solver storage and result count for the slider.
// @retail 0x314dd0
void c_physlib_prismatic::info(s_physlib_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_prismatic_operation_bytes;
	output->term_bytes = k_prismatic_term_bytes;
	output->result_count = k_physlib_prismatic_results;
}

// Saves the sleep thresholds and squared shape radius, leaving out the reference poses.
// @retail 0x314450
void c_physlib_motion_deactivator::export_description(s_physlib_deactivation_settings *description) const
{
	description->strict_distance_limit = strict_distance_limit;
	description->strict_rotation_distance_limit = strict_rotation_distance_limit;
	description->relaxed_distance_limit = relaxed_distance_limit;
	description->relaxed_rotation_distance_limit = relaxed_rotation_distance_limit;
	// The description carries the float's bits in a long, including the unset value.
	description->radius_squared = *(long const *)&radius_squared;
}

// Restores the sleep thresholds and squared shape radius without changing either reference pose.
// @retail 0x314480
void c_physlib_motion_deactivator::import_description(s_physlib_deactivation_settings const *description)
{
	strict_distance_limit = description->strict_distance_limit;
	strict_rotation_distance_limit = description->strict_rotation_distance_limit;
	relaxed_distance_limit = description->relaxed_distance_limit;
	relaxed_rotation_distance_limit = description->relaxed_rotation_distance_limit;
	// The saved word holds the float's bits.
	radius_squared = *(float const *)&description->radius_squared;
}

// Copies the ball and socket joint's bodies, priority and pivots into its description.
// This and the following callbacks transfer settings between live objects and their saved descriptions.
// Joint imports leave both bodies unchanged.
// @retail 0x314090
void __cdecl physlib_ball_socket_export(c_physlib_ball_socket *object, s_physlib_ball_socket_description *description)
{
	object->export_description(description);
}

// Restores the ball and socket joint's priority and pivots.
// @retail 0x3140a0
void __cdecl physlib_ball_socket_import(c_physlib_ball_socket *object,
	s_physlib_ball_socket_description const *description)
{
	object->import_description(description);
}

// Writes both sets of sleep limits and the squared radius to the saved settings.
// @retail 0x314350
void __cdecl physlib_deactivator_export_settings(c_physlib_motion_deactivator *object, s_physlib_deactivation_settings *description)
{
	object->export_description(description);
}

// Loads both sets of sleep limits and the squared radius into the deactivator.
// @retail 0x314360
void __cdecl physlib_deactivator_import_settings(c_physlib_motion_deactivator *object, s_physlib_deactivation_settings const *description)
{
	object->import_description(description);
}

// Saves the spring's bodies, priority, pivots and rest length.
// @retail 0x314830
void __cdecl physlib_spring_export_description(c_physlib_spring *object, s_physlib_spring_description *description)
{
	object->export_description(description);
}

// Loads the spring's priority, pivots and rest length.
// @retail 0x314840
void __cdecl physlib_spring_import_description(c_physlib_spring *object,
	s_physlib_spring_description const *description)
{
	object->import_description(description);
}

// Saves the slider's bodies, priority and joint settings.
// @retail 0x314b80
void __cdecl physlib_prismatic_export_description(c_physlib_prismatic *object,
	s_physlib_prismatic_description *description)
{
	object->export_description(description);
}

// Loads priority and slider settings even if the axes or limits fail validation.
// @retail 0x314b90
void __cdecl physlib_prismatic_import_description(c_physlib_prismatic *object, s_physlib_prismatic_description const *description)
{
	object->import_description(description);
}

static __forceinline float physlib_vector_dot_xyz(__m128 first, __m128 second)
{
	__m128 product = _mm_mul_ps(first, second);
	__m128 y = _mm_shuffle_ps(product, product, k_physlib_splat_y);
	__m128 z = _mm_shuffle_ps(product, product, k_physlib_splat_z);
	y = _mm_add_ss(y, product);
	z = _mm_add_ss(z, y);
	float dot;
	_mm_store_ss(&dot, z);
	return dot;
}

// Returns true if the two directions on body B are perpendicular unit vectors within tolerance
// and the minimum travel does not exceed the maximum.
// @retail 0x314e00
s_physlib_bool_result c_physlib_prismatic::valid() const
{
	if (!(fabs(fabs(physlib_vector_dot_xyz(axis_b, perpendicular_b))) < k_prismatic_axis_tolerance))
		return false;
	if (!(fabs(physlib_vector_dot_xyz(perpendicular_b, perpendicular_b) - 1.0f) < k_prismatic_axis_tolerance))
		return false;
	if (!(fabs(physlib_vector_dot_xyz(axis_b, axis_b) - 1.0f) < k_prismatic_axis_tolerance))
		return false;
	if (minimum > maximum)
		return false;
	return true;
}

CHECK_OFFSET(c_physlib_body_motion_state, m_rotation, 0x30);
CHECK_OFFSET(c_physlib_body_motion_state, m_transform.m_translation, 0xb0);

// Returns the sum of squares of all four quaternion components.
static __forceinline float physlib_vector_length_squared(__m128 delta)
{
	__m128 squared = _mm_mul_ps(delta, delta);
	__m128 sum = _mm_add_ps(_mm_shuffle_ps(squared, squared, k_shuffle_swap_halves), squared);
	sum = _mm_add_ps(sum, _mm_shuffle_ps(sum, sum, k_shuffle_swap_adjacent));
	float length_squared;
	_mm_store_ss(&length_squared, sum);
	return length_squared;
}

// Returns true if the body has moved and turned less than the strict sleep limits since its reference pose.
// Each test starts with a reference position of FLT_MAX and an identity rotation.
// It saves the body's pose as its own reference pose only when the body fails that test.
// The deactivator receives a generic body pointer. Both tests compare the rigid body origin
// and the orientation quaternion (four rotation components).
// Both sleep tests scale the squared quaternion difference by the squared shape radius.
// @retail 0x3144b0
s_physlib_sleep_test_result c_physlib_motion_deactivator::physlib_body_can_sleep_strict(void *body)
{
	c_physlib_rigid_body_view *body_view = (c_physlib_rigid_body_view *)body;
	__m128 position_delta = _mm_sub_ps(strict_position, body_view->m_motion->m_transform.m_translation.m_quad);
	float distance_squared = physlib_vector_dot_xyz(position_delta, position_delta);
	__m128 rotation = body_view->m_motion->m_rotation.m_quad;
	float rotation_delta_squared = physlib_vector_length_squared(_mm_sub_ps(strict_rotation, rotation));
	if (distance_squared < strict_distance_limit * strict_distance_limit &&
		rotation_delta_squared * radius_squared < strict_rotation_distance_limit * strict_rotation_distance_limit)
		return true;
	strict_rotation = rotation;
	strict_position = body_view->m_motion->m_transform.m_translation.m_quad;
	return false;
}

// Returns true if the body's translation and rotation both fall below the relaxed sleep limits.
// The relaxed test measures changes from its own reference pose and replaces it only on failure.
// @retail 0x314580
s_physlib_sleep_test_result c_physlib_motion_deactivator::physlib_body_can_sleep_relaxed(void *body)
{
	c_physlib_rigid_body_view *body_view = (c_physlib_rigid_body_view *)body;
	__m128 position_delta = _mm_sub_ps(relaxed_position, body_view->m_motion->m_transform.m_translation.m_quad);
	float distance_squared = physlib_vector_dot_xyz(position_delta, position_delta);
	__m128 rotation = body_view->m_motion->m_rotation.m_quad;
	float rotation_delta_squared = physlib_vector_length_squared(_mm_sub_ps(relaxed_rotation, rotation));
	if (distance_squared < relaxed_distance_limit * relaxed_distance_limit &&
		rotation_delta_squared * radius_squared < relaxed_rotation_distance_limit * relaxed_rotation_distance_limit)
		return true;
	relaxed_rotation = rotation;
	relaxed_position = body_view->m_motion->m_transform.m_translation.m_quad;
	return false;
}

struct s_physlib_deactivation_bounds
{
	__m128 minimum;
	__m128 maximum;
};

class c_physlib_deactivation_shape
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void unused_copy_name_slot() = 0;
	virtual void unused_set_name_slot() = 0;
	virtual void unused_get_type_descriptor_slot() = 0;
	virtual void unused_add_referenced_object_slot() = 0;
	virtual void unused_shape_kind_slot() = 0;
	virtual void bounds(void const *transform, float tolerance, s_physlib_deactivation_bounds *output) const = 0;
};

extern __declspec(align(16)) const float g_physlib_identity_transform[k_physlib_transform_float_count];

// Updates and returns the squared shape radius used by both sleep tests.
// The radius is half the diagonal of the bounds at the identity transform. Only the three spatial
// coordinates contribute. A missing shape gives a squared radius of -1,
// so rotation passes both sleep tests with positive limits.
// @retail 0x314650
float c_physlib_motion_deactivator::update_radius_squared(c_physlib_deactivation_shape const *shape)
{
	if (shape)
	{
		s_physlib_deactivation_bounds box;
		shape->bounds(g_physlib_identity_transform, 0.0f, &box);
		__m128 extent = _mm_sub_ps(box.maximum, box.minimum);
		__m128 scale = _mm_set_ss(0.5f);
		scale = _mm_shuffle_ps(scale, scale, k_physlib_splat_x);
		__m128 half_extents = _mm_mul_ps(scale, extent);
		__m128 squared = _mm_mul_ps(half_extents, half_extents);
		__m128 y = _mm_shuffle_ps(squared, squared, k_physlib_splat_y);
		__m128 z = _mm_shuffle_ps(squared, squared, k_physlib_splat_z);
		y = _mm_add_ss(y, squared);
		z = _mm_add_ss(z, y);
		float result;
		_mm_store_ss(&result, z);
		radius_squared = result;
	}
	else
		radius_squared = k_deactivator_radius_squared_unset;
	return radius_squared;
}
