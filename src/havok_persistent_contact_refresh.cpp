// @flags /O2 /GL-
#include "contact_manager_318c10.h"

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

// Refresh persistent points through the id map, then notify listeners when
// the per-pair delay expires.
// @retail 0x318fb0
void c_havok_contact_constraint_manager::processed(lane_a_contact_body const *first,
	lane_a_contact_body const *second, void const *, void const *input)
{
	s_havok_contact_update_list const *output = *(s_havok_contact_update_list const * const *)input;
	s_havok_identified_contact_point const *entry = output->data;
	for (long i = output->size - 1; i >= 0; --i, ++entry)
	{
		lane_b_contact_point &point = constraint.points.data[constraint.ids.data[entry->id]];
		point.position = entry->point.position;
		point.normal = entry->point.normal;
	}
	if (--unknownc == 0)
	{
		lane_a_contact_entity *entity_a = first->entity;
		lane_a_contact_entity *entity_b = second->entity;
		unsigned short delay = lane_a_contact_delay(entity_b);
		if (lane_a_contact_delay(entity_a) < delay)
			delay = lane_a_contact_delay(entity_a);
		unknownc = delay + 1;
		s_havok_contact_event_header event;
		lane_a_contact_processed_payload payload = {this, first, second, input};
		memcpy(event.unknown0,&payload.manager,4);
		memcpy(event.unknown0+4,&payload.a,8);
		memcpy(event.unknown0+12,&payload.input,4);
		havok_world_notify_contacts_processed((s_havok_contact_event_world *)world,&event);
		if (entity_a->listeners_60.size)
			havok_entity_notify_contacts_updated((s_havok_event_listener_groups *)entity_a,&event);
		if (entity_b->listeners_60.size)
			havok_entity_notify_contacts_updated((s_havok_event_listener_groups *)entity_b,&event);
	}
}
