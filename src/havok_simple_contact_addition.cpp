// @flags /O2 /GL-
// The simple contact manager reports a new contact and its closing speed to the world and both entities.
#include "havok_simple_contact_manager.h"
#include "havok_motion_accessors.h"

struct s_havok_contact_point_plane { __m128 position, normal; };
struct s_havok_simple_contact_event : s_havok_contact_event_header
{
	s_havok_contact_point_plane *point;
	void *properties;
	float speed;
	// The original event reserves four bytes after the speed.
	unsigned long unknown20;
};
void __cdecl havok_world_notify_contact_created(s_havok_contact_event_world *, s_havok_contact_event_header *);
void __cdecl havok_entity_body_report_new_contact(s_havok_event_listener_groups *, s_havok_contact_event_header *);

static __forceinline c_havok_keyframed_motion *havok_simple_contact_get_motion(s_havok_contact_entity const *entity)
{
	c_havok_keyframed_motion *motion;
	memcpy(&motion, (unsigned char const *)entity + 0x3c, sizeof(motion));
	return motion;
}

// Project the velocity of B relative to A onto the contact normal at the contact point.
// Keeping both velocities local to this helper isolates them from the event callbacks.
static __forceinline float havok_contact_get_closing_speed(s_havok_contact_entity const *entity_a,
	s_havok_contact_entity const *entity_b, s_havok_contact_point_plane const *point)
{
	__m128 velocity_a, velocity_b;
	havok_simple_contact_get_motion(entity_a)->velocity_at(&point->position, &velocity_a);
	havok_simple_contact_get_motion(entity_b)->velocity_at(&point->position, &velocity_b);
	__m128 relative = _mm_sub_ps(velocity_b, velocity_a);
	__m128 products = _mm_mul_ps(relative, point->normal);
	float speed;
	_mm_store_ss(&speed, _mm_add_ss(_mm_shuffle_ps(products, products, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(products, products, 0x55), products)));
	return speed;
}

// Listeners receive a copy of the point. The simple manager always uses contact ID zero here.
// @retail 0x318a90
unsigned short c_havok_simple_contact_manager::add(s_havok_contact_entity_body const *first,
	s_havok_contact_entity_body const *second, void const *, s_havok_contact_point_plane const *point)
{
	s_havok_contact_entity *entity_a = a;
	s_havok_contact_entity *entity_b = b;
	float speed = havok_contact_get_closing_speed(entity_a, entity_b, point);
	s_havok_contact_point_plane copy;
	copy.position = point->position;
	copy.normal = point->normal;
	s_havok_simple_contact_event event;
	s_havok_contact_removed_payload payload;
	payload.id = 0;
	payload.manager = this;
	memcpy(event.contact_payload, &payload.id, sizeof(payload.id));
	memcpy(event.contact_payload + 4, &payload.manager, 4);
	memcpy(event.contact_payload + 8, &first, 4);
	memcpy(event.contact_payload + 12, &second, 4);
	event.point = &copy;
	event.properties = 0;
	event.speed = speed;
	havok_world_notify_contact_created(world, &event);
	if (entity_a->constraint_or_contact_listeners.size)
		havok_entity_body_report_new_contact(entity_a, &event);
	if (entity_b->constraint_or_contact_listeners.size)
		havok_entity_body_report_new_contact(entity_b, &event);
	return 0;
}
