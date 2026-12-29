// @flags /O2 /GL-
// Havok (third-party physics library): adding a new contact point to the contact constraint of two bodies,
// with the friction and restitution (bounce) of their materials, and telling the listeners about it.
#include "havok_contact_response.h"
#include "havok_shape_type_names.h"
#include "havok_constraint_manager.h"
#include "havok_motion_base.h"
#include "havok_closest_hit_collector.h"
#include "havok_body_motion_entity.h"
#include "layout_checks.h"
#include "havok_world_step.h"
#include <math.h>
#include "havok_world_contact_events.h"
#include "havok_entity_contact_events.h"
#include "havok_world_object_dispatch.h"

CHECK_OFFSET(s_havok_collision_step_state, solver_timing.substep_time, 0x30);

enum { k_maximum_count_before_add = 250 };

#define k_contact_bounce_distance_scale 1.3f
#define k_contact_inverse_mass_epsilon 1.0e-10f
#define k_contact_initial_impulse_fraction 0.2f

// Reads a body's friction or restitution as a float. The material pointer is the address of the
// body's response_type, and the offset leads from there to the field.
// The body stores each float's bits in a long.
#define HAVOK_MATERIAL_COEFFICIENT(material, field) \
	(*(float const *)((material) + ((long)offsetof(c_havok_rigid_body, field) - \
		(long)offsetof(c_havok_rigid_body, response_type))))

// Follows child shapes back to the root body that identifies the entity.
static __forceinline s_havok_contact_entity_body const *havok_contact_get_root_body(s_havok_contact_entity_body const *start)
{
	s_havok_contact_entity_body const *body = start;
	while (body->parent)
	{
		body = body->parent;
	}
	return body;
}

// Returns the rigid body's motion, whatever kind of motion it uses.
static __forceinline c_motion_dispatch *havok_constraint_contact_get_motion(s_havok_contact_entity const *entity)
{
	// All motions share the velocity query and inverse mass fields of this view.
	return (c_motion_dispatch *)((c_havok_rigid_body const *)entity)->motion;
}

// Returns a reference to the float at the given byte offset in a contact property record.
// Direct field access changes the code for the initial impulse. The byte offset keeps the
// original sequence of floating-point operations while naming the field in the property record.
static __forceinline float &havok_contact_get_property_float(s_havok_contact_property *property, long offset)
{
	return *(float *)((unsigned char *)property + offset);
}

#define HAVOK_CONTACT_PROPERTY(property, field) \
	havok_contact_get_property_float(property, (long)offsetof(s_havok_contact_property, field))

// Copies the point, signed separation and normal into the solver.
static __forceinline void havok_contact_copy_point_geometry(s_havok_solver_contact_point *to, s_havok_solver_contact_point const *from)
{
	// The separation is stored last, through a reference, to match the original's code.
	float separation = from->position.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane];
	to->position = from->position;
	to->normal = from->normal;
	float &slot = to->position.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane];
	slot = separation;
}

// Adds a contact point to the constraint and returns its id or k_havok_contact_id_none on overflow or rejection.
// The first point adds the constraint to the world. Listeners can change the friction and restitution,
// which start at the geometric means of the two bodies' values.
// input points to the current step's s_havok_collision_step_state.
// @retail 0x318c10
unsigned short c_havok_contact_constraint_manager::add(s_havok_contact_entity_body const *first,
	s_havok_contact_entity_body const *second, void const *input, s_havok_solver_contact_point const *point)
{
	long count = contacts().property_count;
	if (count > k_maximum_count_before_add)
	{
		return k_havok_contact_id_none;
	}
	s_havok_contact_entity *entity_a = havok_contact_get_root_body(first)->entity;
	s_havok_contact_entity *entity_b = havok_contact_get_root_body(second)->entity;
	if (count == 0)
	{
		((s_havok_world_constraint_view *)world)->havok_world_add_constraint(&constraint);
	}
	s_havok_solver_contact_point *added_point;
	s_havok_contact_property *property;
	long id = contacts().add(&added_point, &property);

	// Project B's velocity relative to A onto the contact normal.
	__m128 velocity_a;
	__m128 velocity_b;
	havok_constraint_contact_get_motion(entity_a)->velocity_at(&point->position, &velocity_a);
	havok_constraint_contact_get_motion(entity_b)->velocity_at(&point->position, &velocity_b);
	__m128 relative = _mm_sub_ps(velocity_b, velocity_a);
	__m128 products = _mm_mul_ps(relative, point->normal);
	float relative_normal_speed;
	_mm_store_ss(&relative_normal_speed, _mm_add_ss(_mm_shuffle_ps(products, products, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(products, products, k_havok_splat_y), products)));

	// The roots are looked up again for their materials to match the original's code.
	unsigned char const *material_a =
		&((c_havok_rigid_body const *)havok_contact_get_root_body(first)->entity)->response_type;
	unsigned char const *material_b =
		&((c_havok_rigid_body const *)havok_contact_get_root_body(second)->entity)->response_type;
	HAVOK_CONTACT_PROPERTY(property, friction) = sqrtf(
		HAVOK_MATERIAL_COEFFICIENT(material_b, friction) * HAVOK_MATERIAL_COEFFICIENT(material_a, friction));
	HAVOK_CONTACT_PROPERTY(property, restitution) = sqrtf(
		HAVOK_MATERIAL_COEFFICIENT(material_b, restitution) * HAVOK_MATERIAL_COEFFICIENT(material_a, restitution));
	havok_contact_copy_point_geometry(added_point, point);

	// World callbacks get a null receiving_entity. Each body then receives its own address.
	// Rejection removes the point after the callbacks and sends removal notifications too.
	// The event has its own block to match the original's code.
	{
		s_havok_constraint_contact_event event;
		event.id = (unsigned short)id;
		event.manager = this;
		event.first = first;
		event.second = second;
		event.point = added_point;
		event.properties = property;
		event.relative_normal_speed = relative_normal_speed;
		event.rejected = _contact_event_accepted;
		havok_world_notify_contact_created((s_havok_contact_event_world *)world, (s_havok_contact_event_header *)&event);
		if (entity_a->constraint_or_contact_listeners.size)
		{
			havok_entity_body_report_new_contact(entity_a, (s_havok_contact_event_header *)&event);
		}
		if (entity_b->constraint_or_contact_listeners.size)
		{
			havok_entity_body_report_new_contact(entity_b, (s_havok_contact_event_header *)&event);
		}
		if (event.rejected == _contact_event_rejected)
		{
			remove((unsigned short)id);
			return k_havok_contact_id_none;
		}
	}

	// Use the restitution left by the listeners. The bias is 1.3 times the bounce distance
	// over one solver substep. The initial impulse uses the reduced mass of the two bodies.
	float substep_seconds = ((s_havok_collision_step_state const *)input)->solver_timing.substep_time;
	float bias = HAVOK_CONTACT_PROPERTY(property, restitution) * substep_seconds *
		relative_normal_speed * k_contact_bounce_distance_scale;
	property->bias = bias;
	HAVOK_CONTACT_PROPERTY(property, distance) = bias + point->position.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane];
	// The small denominator term covers two bodies with zero inverse mass.
	float reduced_mass = 1.0f / (havok_constraint_contact_get_motion(entity_a)->inverse_mass
		+ havok_constraint_contact_get_motion(entity_b)->inverse_mass + k_contact_inverse_mass_epsilon);
	property->impulse = reduced_mass *
		(HAVOK_CONTACT_PROPERTY(property, restitution) + 1.0f) *
		relative_normal_speed * k_contact_initial_impulse_fraction;
	return (unsigned short)id;
}
