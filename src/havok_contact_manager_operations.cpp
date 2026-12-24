// @flags /O2 /GL-
// Havok (third-party physics library): an object that keeps the object it
// was made for, with one reference.
#include "havok_contact_factories.h"
#include "havok_simple_contact_manager.h"
#include "havok_constraint_manager.h"

// Creates a manager that reports contact events for two entities to the world and their listeners.
// @retail 0x318b90
c_havok_simple_contact_factory::c_havok_simple_contact_factory(void *owner)
	: owner(owner)
{
}

#include "havok_constraint_aggregate.h"
#include "havok_simple_contact_manager.h"

// @retail 0x318e60
void c_havok_contact_constraint_manager::remove(unsigned short id)
{
	s_havok_event_listener_groups *first = contacts().first_body;
	s_havok_event_listener_groups *second = contacts().second_body;
	s_havok_contact_event_header event;
	s_havok_contact_removed_payload payload;
	payload.id = id;
	payload.manager = this;
	payload.a = first;
	payload.b = second;
	memcpy(event.contact_payload, &payload.id, sizeof(payload.id));
	memcpy(event.contact_payload + 4, &payload.manager, 12);
	havok_world_notify_contact_removed((s_havok_contact_event_world *)world, &event);
	if (first->constraint_or_contact_listeners.size)
		havok_entity_notify_contact_removed(first, &event);
	if (second->constraint_or_contact_listeners.size)
		havok_entity_notify_contact_removed(second, &event);
	contacts().remove(id);
	if (contacts().property_count == 0)
	{
		long previous_flag = world->is_locked;
		world->is_locked = 0;
		world->havok_world_remove_constraint(&constraint);
		world->is_locked = previous_flag;
	}
}

// The two entities are read before the allocation, and the manager is built
// without a reference count store and with its fields assigned after the
// delay (see havok_contact_manager.h), as retail does.
// @retail 0x318bb0
c_havok_simple_contact_manager *c_havok_simple_contact_factory::havok_simple_contact_manager_create(
    s_havok_contact_entity_body const *first, s_havok_contact_entity_body const *second, void const *input)
{
	s_havok_contact_entity *const a = first->entity;
	s_havok_contact_entity *const b = second->entity;
	return new c_havok_simple_contact_manager((s_havok_contact_event_world *)owner, a, b);
}
