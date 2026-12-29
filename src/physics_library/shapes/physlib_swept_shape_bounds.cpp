// @flags /O2 /GL-
// The bounding box covers the child at both ends of the body's linear motion over one time step.
#include <xmmintrin.h>
#include "physlib_swept_shape.h"

// The child as this query sees it. The functions before get_bounds are never called here.
class c_physlib_bounded_child_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void shape_kind_slot() {}
	virtual void get_bounds(void *transform, float tolerance, s_physlib_swept_bounds *out) {}
};

// This view reads the duration of one simulation step from c_physlib_world.
struct s_physlib_world_time_step
{
	char world_through_step_input[0x150];
	float time_step; // delta_time of c_physlib_world, in seconds.
};

// This view reads m_linear_velocity from c_physlib_body_motion_state in world units per second.
struct s_physlib_body_linear_motion
{
	char motion_header_through_rotation[0x40];
	__m128 velocity;
};

// This view reads m_world and m_motion from the c_physlib_rigid_body_view that owns the shape.
// world is null while the body belongs to no world.
struct s_physlib_swept_shape_owner
{
	char reference_header[8]; // Virtual table, block size and reference count.
	s_physlib_world_time_step *world;
	char shape_and_body_fields[0x30];
	s_physlib_body_linear_motion *motion;
};

// Expands the child's bounding box to cover one step of the owner's linear motion.
// It does this at any speed, while contact queries ignore the motion of a body below speed_threshold.
// Without an owner in a world, the bounds remain those of the child.
// @retail 0x2dbe10
void c_physlib_swept_shape::get_bounds(void *transform, float tolerance, s_physlib_swept_bounds *out)
{
	((c_physlib_bounded_child_shape *)child)->get_bounds(transform, tolerance, out);
	s_physlib_swept_shape_owner *owner = (s_physlib_swept_shape_owner *)owner_body;
	__m128 sweep;
	if (owner && owner->world)
	{
		__m128 scalar = _mm_set_ss(owner->world->time_step);
		sweep = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, k_physlib_splat_x), owner->motion->velocity);
	}
	else
	{
		sweep = _mm_setzero_ps();
	}
	__m128 maximum = out->maximum;
	out->maximum = _mm_max_ps(_mm_add_ps(maximum, sweep), maximum);
	__m128 minimum = out->minimum;
	out->minimum = _mm_min_ps(_mm_add_ps(minimum, sweep), minimum);
}
