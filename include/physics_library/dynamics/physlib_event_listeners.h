/* The interface of the listeners that the physics world and its bodies call, and the lists that hold them.
   The world reports contacts, changes in its membership and its own destruction. Its members are the entities,
   actions, query volumes and constraints that join or leave it. Each body also has its own contact listeners. */

#ifndef PHYSLIB_EVENT_LISTENERS_H
#define PHYSLIB_EVENT_LISTENERS_H

enum { k_physlib_contact_payload_bytes = 0x10 };

/* The contact manager reuses the event for the world and both bodies. The payload depends on the event kind. */
struct s_physlib_contact_event_header
{
	char contact_payload[k_physlib_contact_payload_bytes];
	void *receiving_entity; /* Null for world callbacks. Entity callbacks set it to the receiving body. */
};

/* Contact callbacks receive the shared event. Membership callbacks receive the object added or removed.
   The listener list determines which slot handles each event. */
class c_physlib_world_event_listener
{
public:
	virtual void contact_added(void *event) = 0;
	virtual void contact_removed_or_volume_removed_or_world_destroyed(void *event) = 0;
	/* Membership here means entity removal or the addition of an action, volume or constraint. */
	virtual void contacts_updated_or_membership_changed(void *event) = 0;
	virtual void entity_added_or_constraint_removed(void *event) = 0;
};

/* A world or entity keeps a list of listeners. Its size includes slots cleared during delivery. */
struct s_physlib_event_listener_array
{
	c_physlib_world_event_listener **data;
	int size;
	int capacity_and_flags; /* Capacity in pointers. The high bit marks storage the list does not own. */
};

/* The world's constraint list and an entity's contact list start at the same offset.
   Only the final list in this view is valid for an entity. The preceding bytes hold other
   entity fields where the world has its action, entity and volume lists.
   The world's own contact listeners are separate, at offset 0xb4. */
struct s_physlib_event_listener_groups
{
	char fields_before_listener_groups[0x3c];
	s_physlib_event_listener_array action_listeners;
	s_physlib_event_listener_array entity_listeners;
	s_physlib_event_listener_array volume_listeners;
	s_physlib_event_listener_array constraint_or_contact_listeners;
};

/* Calls the method named by slot on every listener in the array and passes it the event.
   Dispatch runs from last to first. Listeners can remove themselves by clearing their entries in the array.
   The second pass closes the gaps without changing the order of the remaining listeners. */
#define PHYSLIB_NOTIFY_EVENT_LISTENERS(array, slot, event) \
	{ \
		for (int i = (array).size - 1; i >= 0; i--) \
		{ \
			c_physlib_world_event_listener *listener = (array).data[i]; \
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
