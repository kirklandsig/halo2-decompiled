/* The physics world reports new contacts and world destruction. It calls listeners in reverse
   registration order, skips cleared slots and closes the gaps after each event. */

#ifndef HAVOK_WORLD_CONTACT_EVENTS_H
#define HAVOK_WORLD_CONTACT_EVENTS_H

struct s_havok_contact_event_world;
struct s_havok_contact_event_header;

/* The world clears the receiving entity before reporting a contact. An entity puts itself in that
   field when sending the event to its own listeners. */
void __cdecl havok_world_notify_contact_created(
	s_havok_contact_event_world *world, s_havok_contact_event_header *event);

/* Destruction listeners receive the world itself after the bodies and query volumes have left. */
void __cdecl havok_world_notify_destruction(s_havok_contact_event_world *world);

#endif
