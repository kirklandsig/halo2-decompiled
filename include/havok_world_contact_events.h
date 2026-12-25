/* The physics world sends contact and destruction events to listeners in reverse registration order. */

#ifndef HAVOK_WORLD_CONTACT_EVENTS_H
#define HAVOK_WORLD_CONTACT_EVENTS_H

struct s_havok_contact_event_world;
struct s_havok_contact_event_header;

/* A null world field marks all three contact events as world notifications. When an entity sends the same
   event to its own listeners, it puts itself in that field. */
void __cdecl havok_world_notify_contact_created(
	s_havok_contact_event_world *world, s_havok_contact_event_header *event);

/* Destruction listeners receive the world itself after the bodies and query volumes have left. */
void __cdecl havok_world_notify_destruction(s_havok_contact_event_world *world);

#endif
