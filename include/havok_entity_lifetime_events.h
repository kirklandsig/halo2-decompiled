#ifndef HAVOK_ENTITY_LIFETIME_EVENTS_H
#define HAVOK_ENTITY_LIFETIME_EVENTS_H
// Havok (third-party physics library): telling everything that listens to an
// entity that it is being destroyed (havok_entity_notify_destroyed) or removed (havok_entity_notify_removed): the
// entity's own listeners, last first, then the objects of two of its arrays,
// which listen through their second base.
#include "havok_referenced_objects.h"

class c_havok_entity_listener_view;

class c_havok_entity_lifetime_listener
{
public:
	virtual void slot_0(c_havok_entity_listener_view *entity) = 0;
	// told that the entity is being destroyed (slot 1) or removed (slot 2)
	virtual void slot_1(c_havok_entity_listener_view *entity) = 0;
	virtual void slot_2(c_havok_entity_listener_view *entity) = 0;
};

// a reference-counted object that listens to the entities it is attached to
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
