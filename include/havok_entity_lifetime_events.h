/* Entities notify their listeners when they leave the world or are destroyed.
   Constraints and actions receive the same events through their second base class. */

#ifndef HAVOK_ENTITY_LIFETIME_EVENTS_H
#define HAVOK_ENTITY_LIFETIME_EVENTS_H
#include "havok_referenced_objects.h"

class c_havok_entity_listener_view;

/* The entity calls separate listener methods for destruction and removal from the world. */
class c_havok_entity_lifetime_listener
{
public:
	virtual void slot_0(c_havok_entity_listener_view *entity) = 0;

	/* Slot 1 handles destruction. Slot 2 handles removal from the world. */
	virtual void slot_1(c_havok_entity_listener_view *entity) = 0;
	virtual void slot_2(c_havok_entity_listener_view *entity) = 0;
};

/* Each constraint or action attached to an entity also receives its lifetime events. */
class c_havok_entity_attachment : public c_havok_referenced_object, public c_havok_entity_lifetime_listener
{
};

/* The entity keeps direct listeners in registration order. Cleared slots remain until compaction. */
struct s_havok_entity_listener_array
{
	c_havok_entity_lifetime_listener **data;
	long size;
	long capacity_and_flags; /* High bit set for storage the array does not own. */
};

/* The entity keeps separate arrays of attached constraints and actions. */
struct s_havok_entity_attachment_array
{
	c_havok_entity_attachment **data;
	long size;
	long capacity_and_flags; /* High bit set for storage the array does not own. */
};

/* These three lists belong to the entity that is leaving the world or being destroyed. */
class c_havok_entity_listener_view
{
public:
	char unknown0[0x7c];
	s_havok_entity_listener_array listeners;
	s_havok_entity_attachment_array constraints;
	s_havok_entity_attachment_array actions;
};

/* Before releasing the deactivator, visit listeners in reverse order, then constraints and actions
   in forward order. Skip cleared slots. */
void __cdecl havok_entity_notify_destroyed(c_havok_entity_listener_view *entity);

/* Use the same order for removal, after the world's listeners run and before the entity leaves its island. */
void __cdecl havok_entity_notify_removed(c_havok_entity_listener_view *entity);

#endif
