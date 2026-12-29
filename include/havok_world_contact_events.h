/* The world registers contact and destruction listeners and allows contact listeners to unregister.
   It reports new contacts and world destruction in reverse registration order, skips cleared slots
   and closes the gaps after each event.
   The classes below that hold a listener list are partial views of the world, c_havok_world in havok_world.h.
   havok_simple_contact_manager.h declares the reports for contacts that end and for processed pairs. */

#ifndef HAVOK_WORLD_CONTACT_EVENTS_H
#define HAVOK_WORLD_CONTACT_EVENTS_H

#include "havok_growable_array.h"
#include "layout_checks.h"

struct s_havok_contact_event_world;
struct s_havok_contact_event_header;

/* Notifies the world's listeners of a new contact.
   The world sets event->receiving_entity to null. Each entity sets it to itself before calling
   its own listeners. havok_event_listeners.h defines the event. */
void __cdecl havok_world_notify_contact_created(
	s_havok_contact_event_world *world, s_havok_contact_event_header *event);

/* Notifies the world's destruction listeners that the world is being destroyed.
   They receive the world itself after the bodies and query volumes have left. */
void __cdecl havok_world_notify_destruction(s_havok_contact_event_world *world);

HAVOK_GROWABLE_ARRAY(s_havok_world_pointer_list, void *);

/* The world as code that adds a destruction listener sees it. Two listeners use it, the one that the six
   boundary volumes share and the contact speed limiter. Both detach when the world is destroyed.
   Pass a pointer to the listener's c_havok_world_removal_listener base (boundary_overlap_listener.h). */
class c_havok_world_destruction_subscription
{
public:
	char unknown0[0x6c];
	s_havok_world_pointer_list destruction_listeners;

	void havok_world_add_destruction_listener(void *destruction_listener);
};

/* The world as code that adds a contact listener sees it. Registration appends a listener.
   Removal clears its slot until the world finishes the event.
   Pass a pointer to the listener's contact interface. Its first three virtual methods match
   the contact callbacks of c_havok_world_event_listener in havok_event_listeners.h. */
class c_havok_world_contact_subscription
{
public:
	char unknown0[0xb4];
	s_havok_world_pointer_list contact_listeners;

	void havok_world_add_contact_listener(void *contact_listener);
};

CHECK_OFFSET(c_havok_world_destruction_subscription, destruction_listeners, 0x6c);
CHECK_OFFSET(c_havok_world_contact_subscription, contact_listeners, 0xb4);

class c_havok_world_contact_listener;

/* The same list of contact listeners with a search for the slot of one of them. */
struct s_havok_world_contact_listeners
{
	c_havok_world_contact_listener **data;
	int size;
	int capacity_and_flags; // A set high bit marks storage owned elsewhere.

	// Returns the first matching slot, or -1 if the listener is absent.
	int index_of(c_havok_world_contact_listener *listener) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == listener)
			{
				return i;
			}
		}
		return -1;
	}
};

/* The world as code that removes a contact listener sees it. listeners is the list that is called
   contact_listeners above. */
class c_havok_world_contact_unsubscription
{
public:
	char unknown0[0xb4];
	s_havok_world_contact_listeners listeners;

	/* Removes a contact listener by clearing its slot.
	   The listener must be registered. Otherwise the search returns -1 and removal
	   clears the slot immediately before the array. */
	void havok_world_remove_contact_listener(c_havok_world_contact_listener *listener);
};
CHECK_OFFSET(c_havok_world_contact_unsubscription, listeners, 0xb4);

#endif
