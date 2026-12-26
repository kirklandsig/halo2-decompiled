/* Each body keeps separate lists for contact, activation and lifetime events.
   It notifies constraints when it leaves the world or is destroyed. c_havok_entity_list_compactor
   closes gaps in the lists of entity listeners, constraints and actions. */

#ifndef HAVOK_CONSTRAINT_ENTITIES_H
#define HAVOK_CONSTRAINT_ENTITIES_H

#include "havok_growable_array.h"

class hkWorld;

/* Removal clears the listener's slot. If the body belongs to a world, it queues the list for compaction. */
class c_havok_constraint_entity_view
{
public:
	char unknown0[8];
	hkWorld *m_world;
	char unknown0c[0x88 - 0xc];
	void **listeners;
	long listener_count;

	/* Returns the listener's index or -1 if the listener is absent. */
	long index_of(void *listener) const
	{
		for (long i = 0; i < listener_count; i++)
			if (listeners[i] == listener)
				return i;
		return -1;
	}

	/* Clears the listener's slot and queues the body for list compaction if it belongs to a world.
	   The listener must be registered. An absent listener selects the slot before the array. */
	void havok_entity_remove_constraint_listener(void *listener);
};

HAVOK_GROWABLE_ARRAY(entity_listener_array, long);

/* The level body and the bodies of game objects keep contact observers here. */
struct s_havok_body_observer_list
{
	char unknown0[0x60];
	entity_listener_array contact_listeners;

	void havok_body_add_contact_listener(long listener);
};
CHECK_OFFSET(s_havok_body_observer_list, contact_listeners, 0x60);

HAVOK_GROWABLE_ARRAY(s_havok_body_activation_listener_array, void *);

/* These listeners receive wake and sleep events for the body. */
struct s_havok_body_activation_listeners
{
	char unknown0[0x70];
	s_havok_body_activation_listener_array pointers;

	void havok_body_add_activation_listener(void *listener);
};
CHECK_OFFSET(s_havok_body_activation_listeners, pointers, 0x70);

/* Removal clears a slot in the body's activation listener list. The listener must be registered.
   Otherwise find returns -1 and removal writes before the array. */
class c_havok_body_activation_listeners
{
public:
	char unknown0[0x70];
	void **entries;
	int entry_count;

	int find(void *entry) const
	{
		for (int i = 0; i < entry_count; i++)
		{
			if (entries[i] == entry)
			{
				return i;
			}
		}
		return -1;
	}

	void havok_body_remove_activation_listener(void *listener);
};

/* Registration appends the constraint address to the body's constraint list. */
class c_havok_entity_listener_list
{
public:
	char unknown0[0x88];
	entity_listener_array constraints;
	void havok_entity_add_constraint_listener(long listener);
};

HAVOK_GROWABLE_ARRAY(s_havok_entity_reference_list, void *);

/* Compaction closes gaps left by removal without changing the order of callbacks. */
class c_havok_entity_list_compactor
{
public:
	char unknown0[0x7c];
	s_havok_entity_reference_list entity_listeners;
	s_havok_entity_reference_list constraints;
	s_havok_entity_reference_list actions;

	void havok_entity_compact_constraints();
	void havok_entity_compact_actions();
	void havok_entity_compact_reference_lists();
};
CHECK_OFFSET(c_havok_entity_list_compactor, entity_listeners, 0x7c);
CHECK_OFFSET(c_havok_entity_list_compactor, constraints, 0x88);
CHECK_OFFSET(c_havok_entity_list_compactor, actions, 0x94);

#endif
