// @flags /O2 /Ob1 /GL- /GX
#include "havok_constraint_aggregate.h"
#include "havok_constraint_entities.h"
bool __cdecl havok_object_is_cache_resident(long value);

inline void havok_release_entity(void *entity)
{
	c_havok_referenced_object *reference = (c_havok_referenced_object *)entity;
	if (--reference->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)reference))
			reference->reference_count = 1;
		else
			delete reference;
	}
}

// slot 3 of 0x415360: the constraint kind's singleton
// @retail 0x319290
void *c_havok_constraint::v3() { return &g_havok_constraint_type; }

// @retail 0x31bac0
void c_havok_constraint::set_entity_a(hkEntity *entity)
{
	if (entity)
	{
		((c_havok_referenced_object *)entity)->reference_count++;
		((c_havok_entity_listener_list *)entity)->havok_entity_add_constraint_listener((long)this);
	}
	if (body_a)
	{
		((c_havok_constraint_entity_view *)body_a)->havok_entity_remove_constraint_listener(this);
		havok_release_entity(body_a);
	}
	body_a = entity;
}
// @retail 0x31bb30
void c_havok_constraint::set_entity_b(hkEntity *entity)
{
	if (entity)
	{
		((c_havok_referenced_object *)entity)->reference_count++;
		((c_havok_entity_listener_list *)entity)->havok_entity_add_constraint_listener((long)this);
	}
	if (body_b)
	{
		((c_havok_constraint_entity_view *)body_b)->havok_entity_remove_constraint_listener(this);
		havok_release_entity(body_b);
	}
	body_b = entity;
}
// @retail 0x31b990
void c_havok_constraint::event_2(hkEntity *entity)
{
	if (owner) ((s_havok_constraint_owner *)owner)->slot1(this);
}
// Entity unlinking precedes the shared registry-reference teardown.
// @retail 0x31b9e0
c_havok_constraint::~c_havok_constraint()
{
	if (body_a)
	{
		((c_havok_constraint_entity_view *)body_a)->havok_entity_remove_constraint_listener(this);
		havok_release_entity(body_a);
	}
	if (body_b)
	{
		((c_havok_constraint_entity_view *)body_b)->havok_entity_remove_constraint_listener(this);
		havok_release_entity(body_b);
	}
}
// @retail 0x31bba0 deleting c_havok_constraint
// @retail 0x31bab0 adjustor c_havok_constraint 8

// the base reference sets the one reference before the interface's vtable;
// "abstract": its stand-in calls it on a buffer, as the class cannot be instantiated
// @retail 0x31bbd0 abstract
c_havok_constraint::c_havok_constraint(const s_havok_constraint_description *description)
{
	owner = 0;
	body_a = 0;
	body_b = 0;
	set_entity_a((hkEntity *)description->body_a);
	set_entity_b((hkEntity *)description->body_b);
	priority = description->priority;
}
