/* The physics world tests the type of an object and of its parents to decide how to add it. This header has
   that test, two of the base types it looks for (query volumes and collision filters) and the methods that
   add query volumes and constraints. Adding a filter through add_referenced_object also rechecks existing
   pairs and overlaps. */

#ifndef PHYSLIB_WORLD_OBJECT_DISPATCH_H
#define PHYSLIB_WORLD_OBJECT_DISPATCH_H

#include "base_definitions.h"

struct s_physlib_type_check_result
{
	bool value;

	s_physlib_type_check_result(bool value_)
	{
		value = value_;
	}
};

/* A short view of c_physlib_type_descriptor. The test reads only the link to the parent. */
class c_physlib_type_chain_entry
{
public:
	long vtable;
	long size_and_reference_count;
	long type_name; /* Address of the name, or zero. */
	c_physlib_type_chain_entry *parent; /* Null at the root. */
};

class c_physlib_typed_object;

/* is_in returns true if this descriptor describes the object's own type or one of its parent types.
   It starts at the object's descriptor, follows parent and compares the addresses. */
class c_physlib_type_check : public c_physlib_type_chain_entry
{
public:
	s_physlib_type_check_result is_in(c_physlib_typed_object *object) const;
};

struct s_physlib_volume_class;
struct s_physlib_filter_class;

extern s_physlib_volume_class g_physlib_query_volume_type;
extern s_physlib_filter_class g_physlib_filter_type;

/* This view of c_physlib_world adds and removes query volumes.
   A query volume tracks overlapping bodies in a box or shape. The world holds a reference until removal. */
class c_contact_query_world
{
public:
	/* Adds the volume to the world and returns it. The world reports initial overlaps,
	   takes a reference and then notifies its insertion listeners. */
	void *add(void *volume);
	void *add(dword address) { return add((void *)address); }

	/* Removes a query volume from the world. The volume must belong to this world.
	   Reports lost overlaps and notifies listeners before dropping the world's reference.
	   The last volume takes the vacated slot. */
	void remove(void *volume);
};

struct s_physlib_world_constraint_view
{
	/* Adds the constraint to the first movable body's island and returns the same constraint.
	   An island is a group of bodies simulated together. The fixed island holds immovable bodies.
	   At least one of the two bodies must be movable. The world wakes the receiving island if needed.
	   If the bodies belong to different islands and neither island is fixed, the world queues a merge. */
	void *physlib_world_add_constraint(void *constraint);
	void *physlib_world_add_constraint(dword address) { return physlib_world_add_constraint((void *)address); }
};

#endif
