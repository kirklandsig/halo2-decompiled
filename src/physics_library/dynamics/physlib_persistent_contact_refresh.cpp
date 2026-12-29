// @flags /O2 /GL-
// The contact manager updates persistent solver contacts and tells listeners about processed pairs.
#include "physlib_constraint_manager.h"
#include "physlib_collision_output.h"
#include "layout_checks.h"

// Updates solver positions and normals on every call. Contact IDs map incoming points to solver slots.
// Only when the countdown expires does the manager notify the world and both bodies' listeners.
// The shorter of the two body delays sets the number of calls skipped between notifications.
// The default delay of -1 counts as 65535, the longest delay.
// The caller must pass both root bodies because the manager reads their owning entities directly.
// @retail 0x318fb0
void c_physlib_contact_constraint_manager::processed(s_physlib_contact_entity_body const *first,
	s_physlib_contact_entity_body const *second, void const *, void const *collision_output)
{
	// The manager interface passes the agent's output as an opaque pointer.
	s_physlib_agent_contact_points const *contacts = ((s_physlib_collision_output const *)collision_output)->points;
	s_physlib_agent_contact_point const *entry = contacts->data;
	for (long i = contacts->count - 1; i >= 0; --i, ++entry)
	{
		s_physlib_solver_contact_point &point = constraint.points.data[constraint.ids.data[entry->id]];
		point.position = entry->position;
		point.normal = entry->normal;
	}

	if (--remaining_update_count == 0)
	{
		s_physlib_contact_entity *entity_a = first->entity;
		s_physlib_contact_entity *entity_b = second->entity;
		unsigned short delay = physlib_contact_delay(entity_b);
		if (physlib_contact_delay(entity_a) < delay)
			delay = physlib_contact_delay(entity_a);
		remaining_update_count = delay + 1;

		// Three copies fill the 16-byte event payload. The middle one takes both body pointers.
		s_physlib_contact_event_header event;
		s_physlib_contact_processed_payload payload = {this, first, second, collision_output};
		memcpy(event.contact_payload, &payload.manager, sizeof(payload.manager));
		memcpy(event.contact_payload + (long)offsetof(s_physlib_contact_processed_payload, a),
			&payload.a, sizeof(payload.a) + sizeof(payload.b));
		memcpy(event.contact_payload + (long)offsetof(s_physlib_contact_processed_payload, collision_output),
			&payload.collision_output, sizeof(payload.collision_output));

		// The world and each entity expose different listener lists through these views.
		physlib_world_notify_contacts_processed((s_physlib_contact_event_world *)world, &event);
		if (entity_a->constraint_or_contact_listeners.size)
			physlib_entity_notify_contacts_updated((s_physlib_event_listener_groups *)entity_a, &event);
		if (entity_b->constraint_or_contact_listeners.size)
			physlib_entity_notify_contacts_updated((s_physlib_event_listener_groups *)entity_b, &event);
	}
}
