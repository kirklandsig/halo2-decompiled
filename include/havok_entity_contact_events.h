
#ifndef HAVOK_ENTITY_CONTACT_EVENTS_H
#define HAVOK_ENTITY_CONTACT_EVENTS_H

struct s_havok_event_listener_groups;
struct s_havok_contact_event_header;

void __cdecl havok_entity_body_report_new_contact(
	s_havok_event_listener_groups *entity, s_havok_contact_event_header *event);

#endif
