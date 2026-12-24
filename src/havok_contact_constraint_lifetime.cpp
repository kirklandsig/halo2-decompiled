// @flags /O2 /Ob1 /GL- /GX
#include "havok_constraint_manager.h"
#include "havok_contact_factories.h"
#include <stddef.h>

typedef char contact_storage_size[sizeof(c_havok_default_contact_constraint) == 0x110 ? 1 : -1];
typedef char contact_inline_offset[offsetof(c_havok_default_contact_constraint, inline_properties) == 0x9c ? 1 : -1];
typedef char manager_storage_offset[offsetof(c_havok_contact_constraint_manager, constraint) == 0x10 ? 1 : -1];
typedef char manager_size[sizeof(c_havok_contact_constraint_manager) == 0x120 ? 1 : -1];

// Empty arrays borrow their inline buffers until they grow.
static __forceinline void initialize_contact_array(s_havok_growable_array *array, void *buffer, long capacity)
{
	array->data = buffer;
	array->size = 0;
	array->capacity_and_flags = capacity | 0x80000000;
}
// Initializes contact storage and solver settings and builds the standard contact equations.
// @retail 0x31c000
c_havok_default_contact_constraint::c_havok_default_contact_constraint()
{
	owner = 0;
	body_b = 0;
	body_a = 0;
	priority = 0;
	initialize_contact_array((s_havok_growable_array *)&ids, inline_ids, 8);
	points.data = 0;
	points.size = 0;
	points.capacity_and_flags = 0x80000000;
	unsigned long *state = (unsigned long *)&solver_data;
	for (long i = 0; i < 8; ++i) state[i] = 0;
	state[8] = 0x3e88d677;
	state[9] = 0x3f08d677;
	state[10] = 0x3f4d41b3;
	state[11] = 0x3f4d41b3;
	initialize_contact_array((s_havok_growable_array *)&properties, inline_properties, 4);
	s_havok_contact_property *p = inline_properties;
	p->impulse = 0; p->bias = 0; ++p;
	p->impulse = 0; p->bias = 0; ++p;
	p->impulse = 0; p->bias = 0; ++p;
	p->impulse = 0; p->bias = 0;
}
// Maintains the contact constraint for two bodies and notifies listeners when their contacts change.
// @retail 0x31c0d0 deleting c_havok_default_contact_constraint
// @retail 0x31c0c0 adjustor c_havok_default_contact_constraint 8

// Maintains the contact constraint for two bodies and notifies listeners when their contacts change.
// @retail 0x319110
c_havok_contact_constraint_manager::c_havok_contact_constraint_manager(c_havok_component_removal_view *owner, hkEntity *first, hkEntity *second)
	: c_havok_referenced_object(preserve_reference())
{
	world = owner;
	constraint.set_entity_a(first);
	constraint.set_entity_b(second);
	remaining_update_count = 1;
}

// Maintains the contact constraint for two bodies and notifies listeners when their contacts change.
// @retail 0x3190a0
c_havok_contact_constraint_manager::~c_havok_contact_constraint_manager()
{
	if (constraint.properties.size) world->havok_world_remove_constraint(&constraint);
}
// @retail 0x319190 deleting c_havok_contact_constraint_manager

// @retail 0x3191c0
c_havok_contact_constraint_manager *c_havok_contact_constraint_factory::create(s_havok_contact_entity_body const *first,
	s_havok_contact_entity_body const *second, void const *input)
{
	hkEntity *a = (hkEntity *)first->entity;
	hkEntity *b = (hkEntity *)second->entity;
	return new c_havok_contact_constraint_manager((c_havok_component_removal_view *)owner, a, b);
}
