// @flags /O2 /GL-
// The manager reports removals immediately and counts down to the next contact update.
// The world receives each event before the entities. Cleanup deletes the manager.
#include "havok_simple_contact_manager.h"

// Removal sends the contact ID and the two entities stored by the manager.
// Creation sends the two contact bodies in place of those entities.
// @retail 0x318980
void c_havok_simple_contact_manager::remove(unsigned short id)
{
	s_havok_contact_entity *first = a;
	s_havok_contact_entity *second = b;
	s_havok_contact_event_header event;
	s_havok_contact_removed_payload payload;
	payload.id = id;
	payload.manager = this;
	payload.a = first;
	payload.b = second;
	memcpy(event.contact_payload,&payload.id,sizeof(payload.id));
	memcpy(event.contact_payload+4,&payload.manager,12);
	havok_world_notify_contact_removed(world,&event);
	if (first->constraint_or_contact_listeners.size)
		havok_entity_notify_contact_removed((s_havok_event_listener_groups *)first,&event);
	if (second->constraint_or_contact_listeners.size)
		havok_entity_notify_contact_removed((s_havok_event_listener_groups *)second,&event);
}

// Reports contact results to the world and both entities when the countdown expires.
// Each report skips the shorter of the two entities' current delays before the next report.
// A stored delay of -1 is read as 65535, so two such entities report every 65536 calls.
// @retail 0x3189f0
void c_havok_simple_contact_manager::processed(s_havok_contact_entity_body const *first,
	s_havok_contact_entity_body const *second, void const *, void const *collision_output)
{
	if (--remaining == 0)
	{
		s_havok_contact_entity *entity_a = first->entity;
		s_havok_contact_entity *entity_b = second->entity;
		unsigned short delay = havok_contact_delay(entity_b);
		if (havok_contact_delay(entity_a) < delay)
			delay = havok_contact_delay(entity_a);
		remaining = delay + 1;
		s_havok_contact_event_header event;
		s_havok_contact_processed_payload payload = {this, first, second, collision_output};
		memcpy(event.contact_payload,&payload.manager,4);
		memcpy(event.contact_payload+4,&payload.a,8);
		memcpy(event.contact_payload+12,&payload.collision_output,4);
		havok_world_notify_contacts_processed(world,&event);
		if (entity_a->constraint_or_contact_listeners.size)
			havok_entity_notify_contacts_updated((s_havok_event_listener_groups *)entity_a,&event);
		if (entity_b->constraint_or_contact_listeners.size)
			havok_entity_notify_contacts_updated((s_havok_event_listener_groups *)entity_b,&event);
	}
}

// @retail 0x318a80
void c_havok_simple_contact_manager::cleanup()
{
	delete this;
}
