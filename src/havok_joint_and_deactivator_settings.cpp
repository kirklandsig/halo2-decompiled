// @flags /O2 /Ob1 /GL-
#include "havok_joint_types.h"
#include <stddef.h>
#include <float.h>
#include <math.h>

typedef char snapshot3_size[(sizeof(c_component_joint_snapshot_3) == 0x40) ? 1 : -1];
typedef char snapshot4_size[(sizeof(c_component_joint_snapshot_4) == 0x30) ? 1 : -1];
typedef char snapshot5_size[(sizeof(c_component_joint_snapshot_5) == 0xa0) ? 1 : -1];
typedef char motion_description_size[(sizeof(s_havok_deactivation_settings) == 0x14) ? 1 : -1];
typedef char motion_object_size[(sizeof(c_havok_motion_deactivator) == 0x60) ? 1 : -1];
typedef char motion_distance_offset[(offsetof(c_havok_motion_deactivator, distance_a) == 0x50) ? 1 : -1];
typedef char ball_results_offset[(offsetof(c_havok_ball_socket, results) == 0x40) ? 1 : -1];
typedef char spring_results_offset[(offsetof(c_havok_spring, results) == 0x44) ? 1 : -1];
typedef char prismatic_results_offset[(offsetof(c_havok_prismatic, results) == 0xac) ? 1 : -1];

// Explicit aligned stores keep all vector clears before the identity lanes.
// @retail 0x314bb0
c_component_joint_snapshot_5::c_component_joint_snapshot_5()
{
	_mm_store_ps(pivot_a.m128_f32, _mm_setzero_ps());
	_mm_store_ps(pivot_b.m128_f32, _mm_setzero_ps());
	_mm_store_ps(axis_a.m128_f32, _mm_setzero_ps());
	_mm_store_ps(axis_b.m128_f32, _mm_setzero_ps());
	_mm_store_ps(perpendicular_b.m128_f32, _mm_setzero_ps());
	_mm_store_ps(frame_b[0].m128_f32, _mm_setzero_ps());
	_mm_store_ps(frame_b[1].m128_f32, _mm_setzero_ps());
	_mm_store_ps(frame_b[2].m128_f32, _mm_setzero_ps());
	frame_b[0].m128_f32[0] = 1.0f;
	frame_b[1].m128_f32[1] = 1.0f;
	frame_b[2].m128_f32[2] = 1.0f;
	minimum = -FLT_MAX;
	maximum = FLT_MAX;
	friction = 0.0f;
}
// @retail 0x3141c0
void c_havok_ball_socket::export_description(c_component_joint_snapshot_4 *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
}
// @retail 0x3142f0
void c_havok_ball_socket::import_description(c_component_joint_snapshot_4 const *description)
{
	import_base(description);
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
}
// @retail 0x3141b0
s_havok_solver_result *c_havok_ball_socket::runtime() { return results; }
// @retail 0x3141f0
void c_havok_ball_socket::info(s_havok_constraint_info *output) const
{
	output->maximum = 0;
	output->result_bytes = 0x24;
	output->op_bytes = 0x90;
	output->result_count = 3;
}
// @retail 0x314980
void c_havok_spring::export_description(c_component_joint_snapshot_3 *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->length = length;
}
// @retail 0x314b50
void c_havok_spring::import_description(c_component_joint_snapshot_3 const *description)
{
	import_base(description);
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
	length = description->length;
}
// @retail 0x314950
s_havok_solver_result *c_havok_spring::runtime() { return results; }
// @retail 0x314960
s_havok_matrix_comparison_result c_havok_spring::valid() const
{
	if (length <= 0.0f) return false;
	return true;
}
// @retail 0x3149b0
void c_havok_spring::info(s_havok_constraint_info *output) const
{
	output->maximum = 0;
	output->result_bytes = 0x1c;
	output->op_bytes = 0x30;
	output->result_count = 1;
}
// Explicit aligned stores retain the retail copy order before virtual validation.
// @retail 0x314cd0
void c_havok_prismatic::import_fields(c_component_joint_snapshot_5 const *description)
{
	_mm_store_ps(pivot_a.m128_f32, description->pivot_a);
	_mm_store_ps(pivot_b.m128_f32, description->pivot_b);
	_mm_store_ps(axis_a.m128_f32, description->axis_a);
	_mm_store_ps(axis_b.m128_f32, description->axis_b);
	minimum = description->minimum;
	maximum = description->maximum;
	_mm_store_ps(perpendicular_b.m128_f32, description->perpendicular_b);
	_mm_store_ps(frame_b[0].m128_f32, description->frame_b[0]);
	_mm_store_ps(frame_b[1].m128_f32, description->frame_b[1]);
	_mm_store_ps(frame_b[2].m128_f32, description->frame_b[2]);
	friction = description->friction;
	valid();
}
// @retail 0x314d50
void c_havok_prismatic::export_description(c_component_joint_snapshot_5 *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->axis_a = axis_a;
	description->axis_b = axis_b;
	description->minimum = minimum;
	description->maximum = maximum;
	description->perpendicular_b = perpendicular_b;
	description->frame_b[0] = frame_b[0];
	description->frame_b[1] = frame_b[1];
	description->frame_b[2] = frame_b[2];
	description->friction = friction;
}
// @retail 0x314fa0
void c_havok_prismatic::import_description(c_component_joint_snapshot_5 const *description)
{
	import_base(description);
	import_fields(description);
}
// @retail 0x314cc0
s_havok_solver_result *c_havok_prismatic::runtime() { return results; }
// @retail 0x314dd0
void c_havok_prismatic::info(s_havok_constraint_info *output) const
{
	output->maximum = 0;
	output->result_bytes = 0x40;
	output->op_bytes = 0x120;
	output->result_count = 7;
}
// @retail 0x314450
void c_havok_motion_deactivator::export_description(s_havok_deactivation_settings *description) const
{
	description->strict_distance_limit = distance_a;
	description->strict_angle_limit = angle_a;
	description->relaxed_distance_limit = distance_b;
	description->relaxed_angle_limit = angle_b;
	description->radius_squared = *(long const *)&radius_squared;
}
// @retail 0x314480
void c_havok_motion_deactivator::import_description(s_havok_deactivation_settings const *description)
{
	distance_a = description->strict_distance_limit;
	angle_a = description->strict_angle_limit;
	distance_b = description->relaxed_distance_limit;
	angle_b = description->relaxed_angle_limit;
	radius_squared = *(float const *)&description->radius_squared;
}

// Serialization callbacks use the standard cdecl convention.
// @retail 0x314090
void __cdecl havok_ball_socket_export(c_havok_ball_socket *object, c_component_joint_snapshot_4 *description)
{ object->export_description(description); }
// Applies the base constraint settings and both pivots to a ball and socket joint.
// @retail 0x3140a0
void __cdecl havok_ball_socket_import(c_havok_ball_socket *object, c_component_joint_snapshot_4 const *description)
{ object->import_description(description); }
// Copies the squared radius and both sets of motion thresholds into a deactivation description.
// @retail 0x314350
void __cdecl havok_deactivator_export_settings(c_havok_motion_deactivator *object, s_havok_deactivation_settings *description)
{ object->export_description(description); }
// Sets the squared radius and both pairs of distance and rotation limits from a description.
// @retail 0x314360
void __cdecl havok_deactivator_import_settings(c_havok_motion_deactivator *object, s_havok_deactivation_settings const *description)
{ object->import_description(description); }
// Copies the spring pivots, length and base joint settings into a description.
// @retail 0x314830
void __cdecl havok_spring_export_description(c_havok_spring *object, c_component_joint_snapshot_3 *description)
{ object->export_description(description); }
// Applies the base constraint settings, both pivots and the spring length from a description.
// @retail 0x314840
void __cdecl havok_spring_import_description(c_havok_spring *object, c_component_joint_snapshot_3 const *description)
{ object->import_description(description); }
// Copies pivots, axes, frame, travel limits and friction from a prismatic joint into a description.
// @retail 0x314b80
void __cdecl havok_prismatic_export_description(c_havok_prismatic *object, c_component_joint_snapshot_5 *description)
{ object->export_description(description); }
// Applies a prismatic joint description and checks the axes and travel limits.
// @retail 0x314b90
void __cdecl havok_prismatic_import_description(c_havok_prismatic *object, c_component_joint_snapshot_5 const *description)
{ object->import_description(description); }

static __forceinline float havok_vector_dot_xyz(__m128 a, __m128 b)
{
	__m128 product = _mm_mul_ps(a, b);
	__m128 y = _mm_shuffle_ps(product, product, 0x55);
	__m128 z = _mm_shuffle_ps(product, product, 0xaa);
	y = _mm_add_ss(y, product);
	z = _mm_add_ss(z, y);
	float value;
	_mm_store_ss(&value, z);
	return value;
}
// @retail 0x314e00
s_havok_matrix_comparison_result c_havok_prismatic::valid() const
{
	if (!(fabs(fabs(havok_vector_dot_xyz(axis_b, perpendicular_b))) < 1.0e-5f)) return false;
	if (!(fabs(havok_vector_dot_xyz(perpendicular_b, perpendicular_b) - 1.0f) < 1.0e-5f)) return false;
	if (!(fabs(havok_vector_dot_xyz(axis_b, axis_b) - 1.0f) < 1.0e-5f)) return false;
	if (minimum > maximum) return false;
	return true;
}

struct s_havok_deactivation_pose
{
	byte unknown00[0x30];
	__m128 rotation;
	byte unknown40[0x70];
	__m128 position;
};
struct s_havok_deactivation_body
{
	byte unknown00[0x3c];
	s_havok_deactivation_pose *frame;
};
static __forceinline float havok_vector_length_squared(__m128 delta)
{
	__m128 squared = _mm_mul_ps(delta, delta);
	__m128 sum = _mm_add_ps(_mm_shuffle_ps(squared, squared, 0x4e), squared);
	sum = _mm_add_ps(sum, _mm_shuffle_ps(sum, sum, 0xb1));
	float value;
	_mm_store_ss(&value, sum);
	return value;
}
// Checks pose changes against the tighter motion limits unless an override keeps the body awake.
// @retail 0x3144b0
s_havok_sleep_test_result c_havok_motion_deactivator::havok_body_can_sleep_strict(void *body)
{
	s_havok_deactivation_body *input = (s_havok_deactivation_body *)body;
	__m128 delta = _mm_sub_ps(position_a, input->frame->position);
	float distance_squared = havok_vector_dot_xyz(delta, delta);
	__m128 rotation = input->frame->rotation;
	float angle_squared = havok_vector_length_squared(_mm_sub_ps(rotation_a, rotation));
	if (distance_squared < distance_a * distance_a &&
		angle_squared * radius_squared < angle_a * angle_a)
		return true;
	rotation_a = rotation;
	position_a = input->frame->position;
	return false;
}
// Checks pose changes against the looser motion limits unless an override keeps the body awake.
// @retail 0x314580
s_havok_sleep_test_result c_havok_motion_deactivator::havok_body_can_sleep_relaxed(void *body)
{
	s_havok_deactivation_body *input = (s_havok_deactivation_body *)body;
	__m128 delta = _mm_sub_ps(position_b, input->frame->position);
	float distance_squared = havok_vector_dot_xyz(delta, delta);
	__m128 rotation = input->frame->rotation;
	float angle_squared = havok_vector_length_squared(_mm_sub_ps(rotation_b, rotation));
	if (distance_squared < distance_b * distance_b &&
		angle_squared * radius_squared < angle_b * angle_b)
		return true;
	rotation_b = rotation;
	position_b = input->frame->position;
	return false;
}

struct s_havok_deactivation_bounds
{
	__m128 minimum, maximum;
};
class c_havok_deactivation_shape
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void bounds(void const *transform, float tolerance, s_havok_deactivation_bounds *output) const = 0;
};
// the identity transform, including the homogeneous position lane; the
// result uses only the three spatial axes
extern __declspec(align(16)) const float g_havok_identity_transform[16];

// Store the squared half-diagonal of the shape's bounds, or -1 without a shape.
// @retail 0x314650
float c_havok_motion_deactivator::update_radius_squared(c_havok_deactivation_shape const *shape)
{
	if (shape)
	{
		s_havok_deactivation_bounds box;
		shape->bounds(g_havok_identity_transform, 0.0f, &box);
		__m128 extent = _mm_sub_ps(box.maximum, box.minimum);
		__m128 scale = _mm_set_ss(0.5f);
		scale = _mm_shuffle_ps(scale, scale, 0);
		__m128 radius = _mm_mul_ps(scale, extent);
		__m128 squared = _mm_mul_ps(radius, radius);
		__m128 y = _mm_shuffle_ps(squared, squared, 0x55);
		__m128 z = _mm_shuffle_ps(squared, squared, 0xaa);
		y = _mm_add_ss(y, squared);
		z = _mm_add_ss(z, y);
		float result;
		_mm_store_ss(&result, z);
		radius_squared = result;
	}
	else
		radius_squared = -1.0f;
	return radius_squared;
}
// @retail 0x3155f0
void c_havok_velocity_bias_contact::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_sizes *sizes = (s_havok_constraint_sizes *)output;
	c_havok_default_contact_constraint::info((s_havok_constraint_info *)sizes);
	sizes->op_bytes += 0x28;
}
// @retail 0x315720
void c_havok_mass_scaled_contact::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_sizes *sizes = (s_havok_constraint_sizes *)output;
	c_havok_default_contact_constraint::info((s_havok_constraint_info *)sizes);
	sizes->op_bytes += 0x88;
}
