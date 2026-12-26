/* The physics world reports changes in membership and contacts. Each body also has its own contact listeners. */

#ifndef HAVOK_EVENT_LISTENERS_H
#define HAVOK_EVENT_LISTENERS_H

enum { k_havok_contact_payload_bytes = 0x10 };

/* The contact manager reuses the event for the world and both bodies. The payload depends on the event kind. */
struct s_havok_contact_event_header
{
	char contact_payload[k_havok_contact_payload_bytes];
	void *receiving_entity; /* Null for world callbacks. Entity callbacks set it to the receiving body. */
};

/* The list determines the callback. For contacts the first three slots report addition, removal and updates. */
class c_havok_world_event_listener
{
public:
	virtual void slot0(void *event) = 0;
	virtual void slot1(void *event) = 0;
	virtual void slot2(void *event) = 0;
	virtual void slot3(void *event) = 0;
};

/* A world or entity keeps a list of listeners. Its size includes slots cleared during delivery. */
struct s_havok_event_listener_array
{
	c_havok_world_event_listener **data;
	int size;
	int capacity;
};

/* The world uses all four lists. On an entity only the final list is used here, for contact events. */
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
