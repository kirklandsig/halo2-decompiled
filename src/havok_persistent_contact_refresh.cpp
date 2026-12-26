// @flags /O2 /GL-
// The contact manager updates persistent solver contacts and tells listeners about processed pairs.
#include "havok_constraint_manager.h"

struct s_havok_identified_contact_point
{
	s_havok_stored_contact_point point;
	unsigned short id;
};
struct s_havok_contact_update_list
{
	s_havok_identified_contact_point const *data;
	long size;
};

// Contact IDs map incoming points to solver slots. Both bodies share a notification countdown
// that skips the smaller of their two delays between events.
// @retail 0x318fb0
void c_havok_contact_constraint_manager::processed(s_havok_contact_entity_body const *first,
	s_havok_contact_entity_body const *second, void const *, void const *collision_output)
{
	s_havok_contact_update_list const *contacts = *(s_havok_contact_update_list const * const *)collision_output;
	s_havok_identified_contact_point const *entry = contacts->data;
	for (long i = contacts->size - 1; i >= 0; --i, ++entry)
	{
		s_havok_solver_contact_point &point = constraint.points.data[constraint.ids.data[entry->id]];
		point.position = entry->point.position;
		point.normal = entry->point.normal;
	}

	// Refresh the solver on every call. Only the notifications wait for the countdown.
	if (--remaining_update_count == 0)
	{
		s_havok_contact_entity *entity_a = first->entity;
		s_havok_contact_entity *entity_b = second->entity;
		unsigned short delay = havok_contact_delay(entity_b);
		if (havok_contact_delay(entity_a) < delay)
			delay = havok_contact_delay(entity_a);
		remaining_update_count = delay + 1;
		s_havok_contact_event_header event;
		s_havok_contact_processed_payload payload = {this, first, second, collision_output};
		// The event starts with four pointers. The middle copy takes both bodies together.
		memcpy(event.contact_payload,&payload.manager,4);
		memcpy(event.contact_payload+4,&payload.a,8);
		memcpy(event.contact_payload+12,&payload.input,4);
		havok_world_notify_contacts_processed((s_havok_contact_event_world *)world,&event);
		if (entity_a->constraint_or_contact_listeners.size)
			havok_entity_notify_contacts_updated((s_havok_event_listener_groups *)entity_a,&event);
		if (entity_b->constraint_or_contact_listeners.size)
			havok_entity_notify_contacts_updated((s_havok_event_listener_groups *)entity_b,&event);
	}
}
