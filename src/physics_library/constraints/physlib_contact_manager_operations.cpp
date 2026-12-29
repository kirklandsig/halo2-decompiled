// @flags /O2 /GL-
// The factory of the contact managers that only report contacts, and the removal of a contact from a manager that also
// has a contact constraint.
#include "physlib_contact_factories.h"
#include "physlib_simple_contact_manager.h"
#include "physlib_constraint_manager.h"
#include <stddef.h>

#define k_contact_removed_payload_pointers_offset ((long)offsetof(s_physlib_contact_removed_payload, manager))

// Initializes the factory for managers that only report contacts.
// The factory starts with one reference and saves the world for the managers it creates.
// @retail 0x318b90
c_physlib_simple_contact_factory::c_physlib_simple_contact_factory(void *owner)
	: owner(owner)
{
}

#include "physlib_contact_constraint_sizes.h"

// Tells the listeners of the world and of both entities that a contact goes away, then removes its point.
// With the last point the constraint leaves the world too. The world is unlocked for that moment, because a
// locked world would only put the removal off.
// @retail 0x318e60
void c_physlib_contact_constraint_manager::remove(unsigned short id)
{
	s_physlib_event_listener_groups *first = contacts().first_body;
	s_physlib_event_listener_groups *second = contacts().second_body;
	s_physlib_contact_event_header event;
	s_physlib_contact_removed_payload payload;
	payload.id = id;
	payload.manager = this;
	payload.a = first;
	payload.b = second;
	// Skip the unused short between the id and the three pointers.
	memcpy(event.contact_payload, &payload.id, sizeof(payload.id));
	memcpy(event.contact_payload + k_contact_removed_payload_pointers_offset, &payload.manager,
		sizeof(payload) - k_contact_removed_payload_pointers_offset);
	physlib_world_notify_contact_removed((s_physlib_contact_event_world *)world, &event);
	if (first->constraint_or_contact_listeners.size)
	{
		physlib_entity_notify_contact_removed(first, &event);
	}
	if (second->constraint_or_contact_listeners.size)
	{
		physlib_entity_notify_contact_removed(second, &event);
	}
	contacts().remove(id);
	if (contacts().property_count == 0)
	{
		long was_locked = world->is_locked;
		world->is_locked = 0;
		world->physlib_world_remove_constraint(&constraint);
		world->is_locked = was_locked;
	}
}

// Creates and returns the manager that reports the contacts of two entities to the listeners of the world and of the
// entities. The input is not used. The entities are read before the allocation, to match the original's code,
// and the manager's reference count is left unset, as in the original.
// @retail 0x318bb0
c_physlib_simple_contact_manager *c_physlib_simple_contact_factory::physlib_simple_contact_manager_create(
	s_physlib_contact_entity_body const *first, s_physlib_contact_entity_body const *second, void const *input)
{
	s_physlib_contact_entity *const entity_a = first->entity;
	s_physlib_contact_entity *const entity_b = second->entity;
	return new c_physlib_simple_contact_manager((s_physlib_contact_event_world *)owner, entity_a, entity_b);
}
