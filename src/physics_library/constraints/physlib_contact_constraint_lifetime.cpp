// @flags /O2 /Ob1 /GL- /GX
// Making and destroying the contact constraint of two colliding bodies and the manager that keeps it.
#include "physlib_constraint_manager.h"
#include "physlib_contact_factories.h"
#include "layout_checks.h"

CHECK_OFFSET(s_physlib_contact_solver_data, tangent_a, 0x20);
CHECK_SIZE(c_physlib_default_contact_constraint, 0x110);
CHECK_OFFSET(c_physlib_default_contact_constraint, inline_properties, 0x9c);
CHECK_OFFSET(c_physlib_contact_constraint_manager, constraint, 0x10);
CHECK_SIZE(c_physlib_contact_constraint_manager, 0x120);

enum
{
	k_cleared_solver_data_word_count = 8,
	k_initial_tangent_x_bits = 0x3e88d677,
	k_initial_tangent_y_bits = 0x3f08d677,
	k_initial_tangent_z_bits = 0x3f4d41b3,
	k_initial_tangent_w_bits = 0x3f4d41b3
};

// Initializes an empty array in the buffer inside its object.
// The array borrows that buffer until it grows and never frees it.
static __forceinline void initialize_contact_array(s_physlib_growable_array *array, void *buffer, long capacity)
{
	array->data = buffer;
	array->size = 0;
	array->capacity_and_flags = capacity | k_physlib_array_unowned_flag;
}

// Initializes an empty contact constraint, its arrays and its shared friction state.
// The constraint starts without bodies or points. The first eight words of solver_data are zero.
// The next four are its tangent_a, set to (1, 2, 3, 3) divided by the
// square root of 14.
// @retail 0x31c000
c_physlib_default_contact_constraint::c_physlib_default_contact_constraint()
{
	owner = 0;
	body_b = 0;
	body_a = 0;
	priority = 0;
	initialize_contact_array((s_physlib_growable_array *)&ids, inline_ids, k_physlib_contact_id_slots);
	points.data = 0;
	points.size = 0;
	points.capacity_and_flags = k_physlib_array_unowned_flag;
	// Word stores clear the flags, impulses, biases and radius, then set the exact float bits.
	unsigned long *state = (unsigned long *)&solver_data;
	for (long i = 0; i < k_cleared_solver_data_word_count; ++i)
	{
		state[i] = 0;
	}
	// Words 8 to 11 are tangent_a. They are set through the same pointer, to match the original's code.
	state[8] = k_initial_tangent_x_bits;
	state[9] = k_initial_tangent_y_bits;
	state[10] = k_initial_tangent_z_bits;
	state[11] = k_initial_tangent_w_bits;
	initialize_contact_array((s_physlib_growable_array *)&properties, inline_properties,
		k_physlib_contact_property_slots);
	// Only impulse and bias are cleared in the four inline slots. Adding a point sets its pairing flag.
	s_physlib_contact_property *property = inline_properties;
	property->impulse = 0;
	property->bias = 0;
	++property;
	property->impulse = 0;
	property->bias = 0;
	++property;
	property->impulse = 0;
	property->bias = 0;
	++property;
	property->impulse = 0;
	property->bias = 0;
}

// Destroys the contact constraint and releases its owned array storage.
// The compiler generates the deleting destructor and an adjustor for the interface at +8.
// The adjustor moves the interface pointer back to the start of the constraint before destruction.
// @retail 0x31c0d0 deleting c_physlib_default_contact_constraint
// @retail 0x31c0c0 adjustor c_physlib_default_contact_constraint 8

// Saves the manager's world and attaches its contact constraint to both bodies.
// The constraint joins the world only with its first contact point. A remaining count of 1 makes the first
// update of the contacts reach the listeners.
// @retail 0x319110
c_physlib_contact_constraint_manager::c_physlib_contact_constraint_manager(
	c_physlib_world_constraint_removal_view *owner, c_physlib_entity_view *first, c_physlib_entity_view *second)
	: c_physlib_referenced_object(preserve_reference())
{
	world = owner;
	constraint.set_entity_a(first);
	constraint.set_entity_b(second);
	remaining_update_count = 1;
}

// Asks the world to remove the manager's contact constraint if contact points remain.
// A locked world queues the removal.
// @retail 0x3190a0
c_physlib_contact_constraint_manager::~c_physlib_contact_constraint_manager()
{
	if (constraint.properties.size)
	{
		world->physlib_world_remove_constraint(&constraint);
	}
}

// @retail 0x319190 deleting c_physlib_contact_constraint_manager

// Makes the manager for a pair of colliding bodies. The input is not used.
// @retail 0x3191c0
c_physlib_contact_constraint_manager *c_physlib_contact_constraint_factory::create(s_physlib_contact_entity_body const *first,
	s_physlib_contact_entity_body const *second, void const *input)
{
	c_physlib_entity_view *entity_a = (c_physlib_entity_view *)first->entity;
	c_physlib_entity_view *entity_b = (c_physlib_entity_view *)second->entity;
	return new c_physlib_contact_constraint_manager((c_physlib_world_constraint_removal_view *)owner, entity_a,
		entity_b);
}
