/* Each body in a new contact can notify its own listeners after the world has seen the contact. */

#ifndef PHYSLIB_ENTITY_CONTACT_EVENTS_H
#define PHYSLIB_ENTITY_CONTACT_EVENTS_H

struct s_physlib_event_listener_groups;
struct s_physlib_contact_event_header;

/* Set the receiving entity on the shared event and call its contact listeners from last to first.
   Close the gaps left by listeners that removed themselves during the callbacks. */
void __cdecl physlib_entity_body_report_new_contact(
	s_physlib_event_listener_groups *entity, s_physlib_contact_event_header *event);

#endif
