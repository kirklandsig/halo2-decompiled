// @flags /O2 /GL-
// The simple contact manager reports a new contact and its closing speed to the world and both entities.
#include "physlib_shuffle_orders.h"
#include "physlib_simple_contact_manager.h"
#include "layout_checks.h"
#include "physlib_motion_accessors.h"
#include "physlib_world_contact_events.h"
#include "physlib_entity_contact_events.h"

struct s_physlib_contact_point_plane { __m128 position, normal; };
struct s_physlib_simple_contact_event : s_physlib_contact_event_header
{
	s_physlib_contact_point_plane *point;
	void *properties;
	float speed;
	unsigned long rejected; // A listener sets this to refuse the contact. This manager ignores it.
};

// Returns the body's motion. The pointer has the keyframed type, but all motions inherit
// the point velocity query from c_motion_dispatch.
static __forceinline c_physlib_keyframed_motion *physlib_simple_contact_get_motion(s_physlib_contact_entity const *entity)
{
	c_physlib_keyframed_motion *motion;
	memcpy(&motion, &((c_physlib_rigid_body const *)entity)->motion, sizeof(motion));
	return motion;
}

// Returns how fast the two bodies approach each other at the contact point. This is the velocity of B relative to A,
// projected onto the contact normal. It is positive while they approach if the normal points from B to A.
// Keeping both velocities local to this helper isolates them from the event callbacks.
static __forceinline float physlib_contact_get_closing_speed(s_physlib_contact_entity const *entity_a,
	s_physlib_contact_entity const *entity_b, s_physlib_contact_point_plane const *point)
{
	__m128 velocity_a, velocity_b;
	physlib_simple_contact_get_motion(entity_a)->velocity_at(&point->position, &velocity_a);
	physlib_simple_contact_get_motion(entity_b)->velocity_at(&point->position, &velocity_b);
	__m128 relative = _mm_sub_ps(velocity_b, velocity_a);
	__m128 products = _mm_mul_ps(relative, point->normal);
	float speed;
	_mm_store_ss(&speed, _mm_add_ss(_mm_shuffle_ps(products, products, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(products, products, k_shuffle_splat_y), products)));
	return speed;
}

// Reports a new contact and its closing speed to listeners on the world and both entities.
// All listeners share the same event and its temporary copy of the point.
// The manager returns contact ID zero even if a listener rejects the contact.
// @retail 0x318a90
unsigned short c_physlib_simple_contact_manager::add(s_physlib_contact_entity_body const *first,
	s_physlib_contact_entity_body const *second, void const *, s_physlib_contact_point_plane const *point)
{
	s_physlib_contact_entity *entity_a = a;
	s_physlib_contact_entity *entity_b = b;
	float speed = physlib_contact_get_closing_speed(entity_a, entity_b, point);
	s_physlib_contact_point_plane point_copy;
	point_copy.position = point->position;
	point_copy.normal = point->normal;
	s_physlib_simple_contact_event event;
	// New contacts and removals use the same payload layout. A new contact puts pointers to the two
	// contact bodies in the entity slots. Each contact body identifies a shape, its key and its placement.
	s_physlib_contact_removed_payload payload;
	payload.id = 0;
	payload.manager = this;
	memcpy(event.contact_payload, &payload.id, sizeof(payload.id));
	memcpy(event.contact_payload + (long)offsetof(s_physlib_contact_removed_payload, manager), &payload.manager, (long)sizeof(payload.manager));
	memcpy(event.contact_payload + (long)offsetof(s_physlib_contact_removed_payload, a), &first, (long)sizeof(first));
	memcpy(event.contact_payload + (long)offsetof(s_physlib_contact_removed_payload, b), &second, (long)sizeof(second));
	event.point = &point_copy;
	event.properties = 0;
	event.speed = speed;
	// As in the original, the simple manager leaves rejected unset before notifying listeners.
	physlib_world_notify_contact_created(world, &event);
	if (entity_a->constraint_or_contact_listeners.size)
		physlib_entity_body_report_new_contact(entity_a, &event);
	if (entity_b->constraint_or_contact_listeners.size)
		physlib_entity_body_report_new_contact(entity_b, &event);
	return 0;
}
