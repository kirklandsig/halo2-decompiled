/* Entities notify their listeners when they leave the world or are destroyed.
   Constraints (joints and contacts) and actions (which act on bodies each step) receive the same
   events through their second base class. */

#ifndef PHYSLIB_ENTITY_LIFETIME_EVENTS_H
#define PHYSLIB_ENTITY_LIFETIME_EVENTS_H
#include "physlib_referenced_objects.h"
#include "physlib_event_listeners.h"
#include "physlib_growable_array.h"

class c_physlib_entity_listener_view;

/* The entity calls separate listener methods for destruction and removal from the world.
   destructor_slot stands for the virtual destructor that s_physlib_constraint_interface in physlib_constraint_types.h has in this place.
   Neither event calls it. */
class c_physlib_entity_lifetime_listener
{
public:
	virtual void destructor_slot() = 0;

	/* Slot 1 handles destruction. Slot 2 handles removal from the world. */
	virtual void on_entity_destroyed(c_physlib_entity_listener_view *entity) = 0;
	virtual void on_entity_removed(c_physlib_entity_listener_view *entity) = 0;
};

/* Each constraint or action attached to an entity also receives its lifetime events. */
class c_physlib_entity_attachment : public c_physlib_referenced_object, public c_physlib_entity_lifetime_listener
{
};

/* The entity keeps direct listeners in registration order. Cleared slots remain until compaction. */
struct s_physlib_entity_listener_array
{
	c_physlib_entity_lifetime_listener **data;
	long size;
	long capacity_and_flags; /* High bit set for storage the array does not own. */
};

/* The entity keeps separate arrays of attached constraints and actions. */
struct s_physlib_entity_attachment_array
{
	c_physlib_entity_attachment **data;
	long size;
	long capacity_and_flags; /* High bit set for storage the array does not own. */
};

/* The entity as its events see it: with its lists of listeners, constraints and actions.
   Lifetime events visit the last three lists. The first contact listener fits inside the entity. */
class c_physlib_entity_listener_view
{
public:
	// c_physlib_rigid_body names these fields through contact_report_delay.
	char entity_fields_before_contact_listeners[0x60];
	s_physlib_event_listener_array contact_listeners;
	c_physlib_world_event_listener *contact_listener_storage;
	s_physlib_growable_array activation_listeners;
	s_physlib_entity_listener_array listeners;
	s_physlib_entity_attachment_array constraints;
	s_physlib_entity_attachment_array actions;
};

/* Notifies listeners, constraints and actions that the entity is being destroyed.
   Visits listeners in reverse order, then constraints and actions in forward order.
   Skips cleared slots. The destructor releases the deactivator, the object that decides when the entity
   can sleep, after these calls. */
void __cdecl physlib_entity_notify_destroyed(c_physlib_entity_listener_view *entity);

/* Notifies listeners, constraints and actions that the entity is leaving the world.
   Uses the same order as destruction. The world's listeners run first.
   The entity still belongs to its island, the group of bodies simulated together, during these calls. */
void __cdecl physlib_entity_notify_removed(c_physlib_entity_listener_view *entity);

#endif
