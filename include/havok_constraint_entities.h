/* Views of the lists in which a physics body keeps its listeners, constraints and actions.
   All classes here describe the same body. Each shows only the lists that one operation needs.
   c_havok_rigid_body in havok_body_motion_entity.h names all of them.
   Each body keeps separate lists for contact, activation and lifetime events.
   It notifies constraints when it leaves the world or is destroyed. An action acts on a list of
   bodies at each simulation step. c_havok_entity_list_compactor closes gaps in the lists of
   entity listeners, constraints and actions. */

#ifndef HAVOK_CONSTRAINT_ENTITIES_H
#define HAVOK_CONSTRAINT_ENTITIES_H

#include "havok_growable_array.h"

class hkWorld;

/* The body as the removal of a constraint sees it, with its list of constraints and its world. A constraint is
   in the list because it listens for the events of the body. */
class c_havok_constraint_entity_view
{
public:
	char unknown0[8];
	hkWorld *m_world;
	char unknown0c[0x88 - 0xc];
	void **constraints;
	long constraint_count;

	/* Returns the constraint's index or -1 if the constraint is absent. */
	long index_of(void *constraint) const
	{
		for (long i = 0; i < constraint_count; i++)
			if (constraints[i] == constraint)
				return i;
		return -1;
	}

	/* Clears the constraint's slot and queues the body for list compaction if it belongs to a world.
	   The constraint must be registered. An absent constraint selects the slot before the array. */
	void havok_entity_remove_constraint_listener(void *constraint);
};
CHECK_OFFSET(c_havok_constraint_entity_view, constraints, 0x88);

HAVOK_GROWABLE_ARRAY(entity_listener_array, long);

/* The level body and the bodies of game objects keep contact observers here.
   Registration appends the listener's address to the list. */
struct s_havok_body_observer_list
{
	char unknown0[0x60];
	entity_listener_array contact_listeners;

	void havok_body_add_contact_listener(long listener);
};
CHECK_OFFSET(s_havok_body_observer_list, contact_listeners, 0x60);

HAVOK_GROWABLE_ARRAY(s_havok_body_activation_listener_array, void *);

/* The body as it takes a listener for its wake and sleep events. Registration appends to the list. */
struct s_havok_body_activation_registration_view
{
	char unknown0[0x70];
	s_havok_body_activation_listener_array listeners;

	void havok_body_add_activation_listener(void *listener);
};
CHECK_OFFSET(s_havok_body_activation_registration_view, listeners, 0x70);

/* The body as it gives up a listener for its wake and sleep events. The list is that of
   s_havok_body_activation_registration_view. Removal clears the listener's slot. The listener must be registered.
   Otherwise find returns -1 and removal writes before the array. */
class c_havok_body_activation_removal_view
{
public:
	char unknown0[0x70];
	void **listeners;
	int listener_count;

	int find(void *listener) const
	{
		for (int i = 0; i < listener_count; i++)
		{
			if (listeners[i] == listener)
			{
				return i;
			}
		}
		return -1;
	}

	void havok_body_remove_activation_listener(void *listener);
};
CHECK_OFFSET(c_havok_body_activation_removal_view, listeners, 0x70);

/* The body as it takes a constraint. Registration appends the constraint's address to the body's list. */
class c_havok_entity_constraint_list
{
public:
	char unknown0[0x88];
	entity_listener_array constraints;
	void havok_entity_add_constraint_listener(long constraint);
};
CHECK_OFFSET(c_havok_entity_constraint_list, constraints, 0x88);

HAVOK_GROWABLE_ARRAY(s_havok_entity_reference_list, void *);

/* Compaction closes gaps left by removal without changing the order of callbacks.
   havok_entity_compact_reference_lists compacts all three lists. */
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
