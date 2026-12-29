// @flags /O2 /GL-
// The contact manager for a pair of bodies that only tells listeners about their contacts. It reports removals
// immediately and counts down to the next contact update. The world receives each event before the two entities, the
// bodies of the pair. physlib_simple_contact_addition.cpp has the report of a new contact.
#include "physlib_simple_contact_manager.h"

// Reports to the world and both entities that a contact has ended. The event carries the contact ID, this manager and
// the two entities stored by it. A new contact reports the two contact bodies instead. Each identifies
// the shape, key and placement on one side of the contact.
// @retail 0x318980
void c_physlib_simple_contact_manager::remove(unsigned short id)
{
	s_physlib_contact_entity *first = a;
	s_physlib_contact_entity *second = b;
	s_physlib_contact_event_header event;
	s_physlib_contact_removed_payload payload;
	payload.id = id;
	payload.manager = this;
	payload.a = first;
	payload.b = second;
	// The two unused bytes after the ID are left out.
	memcpy(event.contact_payload,&payload.id,sizeof(payload.id));
	memcpy(event.contact_payload+(long)offsetof(s_physlib_contact_removed_payload, manager),&payload.manager,
		sizeof(payload.manager)+sizeof(payload.a)+sizeof(payload.b));
	physlib_world_notify_contact_removed(world,&event);
	if (first->constraint_or_contact_listeners.size)
		physlib_entity_notify_contact_removed((s_physlib_event_listener_groups *)first,&event);
	if (second->constraint_or_contact_listeners.size)
		physlib_entity_notify_contact_removed((s_physlib_event_listener_groups *)second,&event);
}

// Reports contact results to the world and both entities when the countdown expires.
// The caller must supply the two root bodies because this function reads their owning entities directly.
// The shorter of the two entities' current delays is the number of calls to skip before the next report.
// A stored delay of -1 is read as 65535, so two such entities report every 65536 calls.
// @retail 0x3189f0
void c_physlib_simple_contact_manager::processed(s_physlib_contact_entity_body const *first,
	s_physlib_contact_entity_body const *second, void const *, void const *collision_output)
{
	if (--remaining == 0)
	{
		s_physlib_contact_entity *entity_a = first->entity;
		s_physlib_contact_entity *entity_b = second->entity;
		unsigned short delay = physlib_contact_delay(entity_b);
		if (physlib_contact_delay(entity_a) < delay)
			delay = physlib_contact_delay(entity_a);
		remaining = delay + 1;
		s_physlib_contact_event_header event;
		s_physlib_contact_processed_payload payload = {this, first, second, collision_output};
		memcpy(event.contact_payload,&payload.manager,sizeof(payload.manager));
		memcpy(event.contact_payload+(long)offsetof(s_physlib_contact_processed_payload, a),&payload.a,
			sizeof(payload.a)+sizeof(payload.b));
		memcpy(event.contact_payload+(long)offsetof(s_physlib_contact_processed_payload, collision_output),
			&payload.collision_output,sizeof(payload.collision_output));
		physlib_world_notify_contacts_processed(world,&event);
		if (entity_a->constraint_or_contact_listeners.size)
			physlib_entity_notify_contacts_updated((s_physlib_event_listener_groups *)entity_a,&event);
		if (entity_b->constraint_or_contact_listeners.size)
			physlib_entity_notify_contacts_updated((s_physlib_event_listener_groups *)entity_b,&event);
	}
}

// Deletes this manager.
// @retail 0x318a80
void c_physlib_simple_contact_manager::cleanup()
{
	delete this;
}
