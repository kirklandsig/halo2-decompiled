/* The physics world reports changes in membership and contacts and notifies listeners when it is destroyed.
   Each body also has its own contact listeners. */

#ifndef HAVOK_EVENT_LISTENERS_H
#define HAVOK_EVENT_LISTENERS_H

enum { k_havok_contact_payload_bytes = 0x10 };

/* The contact manager reuses the event for the world and both bodies. The payload depends on the event kind. */
struct s_havok_contact_event_header
{
	char contact_payload[k_havok_contact_payload_bytes];
	void *receiving_entity; /* Null for world callbacks. Entity callbacks set it to the receiving body. */
};

/* Contact callbacks receive the shared event. Membership callbacks receive the object added or removed.
   The listener list determines which slot handles each event. */
class c_havok_world_event_listener
{
public:
	virtual void slot0(void *event) = 0; /* Contact added. */
	virtual void slot1(void *event) = 0; /* Contact or volume removed, or world destroyed. */
	virtual void slot2(void *event) = 0; /* Contact updated, entity removed, or action, volume or constraint added. */
	virtual void slot3(void *event) = 0; /* Entity added or constraint removed. */
};

/* A world or entity keeps a list of listeners. Its size includes slots cleared during delivery. */
struct s_havok_event_listener_array
{
	c_havok_world_event_listener **data;
	int size;
	int capacity_and_flags; /* Capacity in pointers. The high bit marks storage the list does not own. */
};

/* The final list holds constraint listeners on the world and contact listeners on an entity.
   The first three lists exist only on the world. Its contact listeners are separate, at offset 0xb4. */
struct s_havok_event_listener_groups
{
	char unknown0[0x3c];
	s_havok_event_listener_array action_listeners;
	s_havok_event_listener_array entity_listeners;
	s_havok_event_listener_array volume_listeners;
	s_havok_event_listener_array constraint_or_contact_listeners;
};

/* Dispatch runs from last to first. Listeners can remove themselves by clearing their slots.
   The second pass closes the gaps without changing the order of the remaining listeners. */
#define HAVOK_NOTIFY_EVENT_LISTENERS(array, slot, event) \
	{ \
		for (int i = (array).size - 1; i >= 0; i--) \
		{ \
			c_havok_world_event_listener *listener = (array).data[i]; \
			if (listener) \
			{ \
				listener->slot(event); \
			} \
		} \
		for (int k = (array).size - 1; k >= 0; k--) \
		{ \
			if ((array).data[k] == 0) \
			{ \
				(array).size--; \
				for (int j = k; j < (array).size; j++) \
				{ \
					(array).data[j] = (array).data[j + 1]; \
				} \
			} \
		} \
	}

#endif
