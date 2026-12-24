// Entities notify their listeners when they leave the world or are destroyed.
// Constraints and actions receive the same events through their second base class.
#ifndef HAVOK_ENTITY_LIFETIME_EVENTS_H
#define HAVOK_ENTITY_LIFETIME_EVENTS_H
#include "havok_referenced_objects.h"

class c_havok_entity_listener_view;

class c_havok_entity_lifetime_listener
{
public:
	virtual void slot_0(c_havok_entity_listener_view *entity) = 0;
	// Slot 1 handles destruction. Slot 2 handles removal from the world.
	virtual void slot_1(c_havok_entity_listener_view *entity) = 0;
	virtual void slot_2(c_havok_entity_listener_view *entity) = 0;
};

class c_havok_entity_attachment : public c_havok_referenced_object, public c_havok_entity_lifetime_listener
{
};

struct s_havok_entity_listener_array
{
	c_havok_entity_lifetime_listener **data;
	long size;
	long capacity_and_flags;
};

struct s_havok_entity_attachment_array
{
	c_havok_entity_attachment **data;
	long size;
	long capacity_and_flags;
};

class c_havok_entity_listener_view
{
public:
	char unknown0[0x7c];
	s_havok_entity_listener_array listeners;
	s_havok_entity_attachment_array constraints;
	s_havok_entity_attachment_array actions;
};

void __cdecl havok_entity_notify_destroyed(c_havok_entity_listener_view *entity);
void __cdecl havok_entity_notify_removed(c_havok_entity_listener_view *entity);

#endif
