// @flags /O2 /Ob1 /GL- /GX
// A constraint connects two bodies, as a joint or a contact does. This file has the common base class,
// c_physlib_constraint. It holds a reference to each body and listens for events from both.
// Each setter registers the new body before releasing the old one.
// c_physlib_rigid_constraint, the base of the joints, is another class. It stands in physlib_constraint_types.h and
// physlib_pivot_joint_construction.cpp.
#include "physlib_contact_constraint_sizes.h"
#include "physlib_constraint_entities.h"
#include "physlib_reference.h"
#include "physlib_components.h"

// Releases one reference to a body and deletes the body with its last one.
// A body in the loaded map's data stays and keeps that reference.
inline void physlib_release_entity(void *entity)
{
	// This view supplies the virtual destructor for the last release.
	c_physlib_referenced_object *reference = (c_physlib_referenced_object *)entity;
	if (--reference->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)reference))
			reference->reference_count = 1;
		else
			delete reference;
	}
}

// Returns the type descriptor of constraints. Contacts and each kind of joint have an override.
// This method occupies slot 3 in the primary virtual table.
// @retail 0x319290
void *c_physlib_constraint::get_type_descriptor() { return &g_physlib_constraint_type; }

// Attaches the first body or detaches it on null. The listener views expose the two registration methods.
// @retail 0x31bac0
void c_physlib_constraint::set_entity_a(c_physlib_entity_view *entity)
{
	if (entity)
	{
		entity->reference_count++;
		((c_physlib_entity_constraint_list *)entity)->physlib_entity_add_constraint_listener((long)this);
	}
	if (body_a)
	{
		((c_physlib_constraint_entity_view *)body_a)->physlib_entity_remove_constraint_listener(this);
		physlib_release_entity(body_a);
	}
	body_a = entity;
}

// Attaches the second body or detaches it on null.
// @retail 0x31bb30
void c_physlib_constraint::set_entity_b(c_physlib_entity_view *entity)
{
	if (entity)
	{
		entity->reference_count++;
		((c_physlib_entity_constraint_list *)entity)->physlib_entity_add_constraint_listener((long)this);
	}
	if (body_b)
	{
		((c_physlib_constraint_entity_view *)body_b)->physlib_entity_remove_constraint_listener(this);
		physlib_release_entity(body_b);
	}
	body_b = entity;
}

// Asks the island that owns the constraint to remove it when either body leaves the world.
// An island groups bodies for simulation. Dropping its reference can destroy the constraint.
// @retail 0x31b990
void c_physlib_constraint::on_entity_removed(c_physlib_entity_view *entity)
{
	if (owner) ((s_physlib_constraint_owner *)owner)->remove_constraint(this);
}

// Detaches the constraint from both bodies. The base destructor then clears any registered name.
// @retail 0x31b9e0
c_physlib_constraint::~c_physlib_constraint()
{
	if (body_a)
	{
		((c_physlib_constraint_entity_view *)body_a)->physlib_entity_remove_constraint_listener(this);
		physlib_release_entity(body_a);
	}
	if (body_b)
	{
		((c_physlib_constraint_entity_view *)body_b)->physlib_entity_remove_constraint_listener(this);
		physlib_release_entity(body_b);
	}
}

// The compiler makes both functions named here. The first destroys the constraint and can free its storage. The
// second does the same for a caller that has a pointer to the constraint interface, which lies at offset 8.
// @retail 0x31bba0 deleting c_physlib_constraint
// @retail 0x31bab0 adjustor c_physlib_constraint 8

// Takes both bodies and the priority from the description. The constraint has no owner until it joins an island.
// The base class sets the reference count to one before the constraint interface is initialized.
// @retail 0x31bbd0 abstract
c_physlib_constraint::c_physlib_constraint(const s_physlib_constraint_description *description)
{
	owner = 0;
	body_a = 0;
	body_b = 0;
	set_entity_a((c_physlib_entity_view *)description->body_a);
	set_entity_b((c_physlib_entity_view *)description->body_b);
	priority = description->priority;
}
