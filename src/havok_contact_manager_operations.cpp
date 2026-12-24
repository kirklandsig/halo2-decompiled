// @flags /O2 /GL-
// Havok (third-party physics library): an object that keeps the object it
// was made for, with one reference.
#include "owned_reference_318b90.h"
#include "lane_a_contact_manager.h"
#include "contact_manager_318c10.h"

// Creates a manager that reports contact events for two entities to the world and their listeners.
// @retail 0x318b90
c_havok_simple_contact_factory::c_havok_simple_contact_factory(void *owner)
	: owner(owner)
{
}

#include "lane_b_constraint_leaves.h"
#include "lane_a_contact_manager.h"

// @retail 0x318e60
void c_havok_contact_constraint_manager::remove(unsigned short id)
{
	s_havok_event_listener_groups *first = contacts().first_body;
	s_havok_event_listener_groups *second = contacts().second_body;
	s_havok_contact_event_header event;
	lane_a_contact_removed_payload payload;
	payload.id = id;
	payload.manager = this;
	payload.a = first;
	payload.b = second;
	memcpy(event.unknown0, &payload.id, sizeof(payload.id));
	memcpy(event.unknown0 + 4, &payload.manager, 12);
	havok_world_notify_contact_removed((s_havok_contact_event_world *)world, &event);
	if (first->listeners_60.size)
		havok_entity_notify_contact_removed(first, &event);
	if (second->listeners_60.size)
		havok_entity_notify_contact_removed(second, &event);
	contacts().remove(id);
	if (contacts().property_count == 0)
	{
		long previous_flag = world->field_12c;
		world->field_12c = 0;
		world->havok_world_remove_constraint(&constraint);
		world->field_12c = previous_flag;
	}
}

// The two entities are read before the allocation, and the manager is built
// without a reference count store and with its fields assigned after the
// delay (see lane_a_contact_manager.h), as retail does.
// @retail 0x318bb0
lane_a_simple_contact_manager *c_havok_simple_contact_factory::havok_simple_contact_manager_create(
    lane_a_contact_body const *first, lane_a_contact_body const *second, void const *input)
{
	lane_a_contact_entity *const a = first->entity;
	lane_a_contact_entity *const b = second->entity;
	return new lane_a_simple_contact_manager((s_havok_contact_event_world *)owner, a, b);
}
