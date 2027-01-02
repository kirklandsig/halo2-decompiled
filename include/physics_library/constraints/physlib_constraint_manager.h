/* A contact manager keeps two bodies apart while they touch and notifies listeners as points change. */

#ifndef PHYSLIB_CONSTRAINT_MANAGER_H
#define PHYSLIB_CONSTRAINT_MANAGER_H

#include "physlib_simple_contact_manager.h"
#include "physlib_contact_constraint_sizes.h"
#include "physlib_contact_constraints.h"
#include "physlib_contact_factories.h"
#include "physlib_boolean.h"
#include "physlib_contact_response.h"
#include "physlib_growable_array.h"

/* The part of the physics world that removes constraints.
   When its last point goes, the contact manager saves the lock byte, clears it to remove the
   constraint at once, and then restores it. The two files that define the methods of this class
   have views with a typed list at the same offset. */
class c_physlib_world_constraint_removal_view
{
public:
	char unknown0[0xfc];
	s_physlib_growable_array pending_constraint_removals;
	char unknown108[0x12c - 0x108];
	char is_locked;
	/* Returns true when it notifies listeners and then removes the constraint immediately.
	   A locked world queues the removal and returns false. */
	c_physlib_boolean physlib_world_remove_constraint(void *constraint);
	/* Removes queued constraints whose first body still has an island. */
	void physlib_world_flush_constraint_removals();
};

/* Each pair owns one constraint. Its first point adds it to the world and its last removal takes it out. */
class c_physlib_contact_constraint_manager : public c_physlib_referenced_object
{
public:
	c_physlib_world_constraint_removal_view *world;
	long remaining_update_count; // Updates until the next notification, initially one
	c_physlib_default_contact_constraint constraint;

	PHYSLIB_REFERENCED_NEW(k_physlib_contact_manager_memory_class)
	c_physlib_contact_constraint_manager(c_physlib_world_constraint_removal_view *owner,
		c_physlib_entity_view *first, c_physlib_entity_view *second);
	virtual ~c_physlib_contact_constraint_manager();
	/* Returns the part of the constraint that adds and removes points in the solver arrays. */
	__forceinline s_physlib_contact_constraint_prefix &contacts()
	{
		return *(s_physlib_contact_constraint_prefix *)&constraint;
	}

	/* Adds a point, reports it to the world and both bodies, and returns its ID.
	   input points to s_physlib_collision_step_state. The bounce distance uses its substep time.
	   Returns k_physlib_contact_id_none (0xffff) if more than 250 points already exist
	   or a listener rejects the new one. */
	virtual unsigned short add(s_physlib_contact_entity_body const *first,
		s_physlib_contact_entity_body const *second,
		void const *input, s_physlib_solver_contact_point const *point);

	/* Notifies the world and both bodies before releasing the ID. For the last point, temporarily
	   unlocks the world so the constraint leaves immediately. */
	virtual void remove(unsigned short id);

	/* Copies the new positions and normals into the solver's points by ID on every call.
	   At the end of the countdown it reports to the world and both bodies. It reads delays as unsigned
	   shorts, so the default of -1 counts as 65535. The smaller delay gives the number of calls to
	   skip between notifications. A delay of zero notifies on every call. */
	virtual void processed(s_physlib_contact_entity_body const *first,
		s_physlib_contact_entity_body const *second, void const *, void const *collision_output);
	virtual void cleanup() { delete this; }

	/* Returns the properties or geometry of the point identified by id.
	   Both lookups require a live ID. Removal shifts later properties and updates their IDs' slots.
	   The geometry in those slots waits for the next processed call. */
	virtual s_physlib_contact_property *property(unsigned short id);
	virtual s_physlib_solver_contact_point *point(unsigned short id);

	/* Appends the live IDs as unsigned shorts in ascending order. */
	virtual void collect(s_physlib_growable_array *out) const;
};

// What listeners receive about a new contact. They can reject it by setting rejected to
// _contact_event_rejected. receiving_entity is null for the world's listeners. For a body's own
// listeners it is that body.
struct s_physlib_constraint_contact_event
{
	unsigned short id;
	c_physlib_contact_constraint_manager *manager;
	s_physlib_contact_entity_body const *first;
	s_physlib_contact_entity_body const *second;
	void *receiving_entity;
	s_physlib_solver_contact_point *point;
	s_physlib_contact_property *properties;
	float relative_normal_speed; // B's velocity relative to A projected onto the contact normal
	long rejected;
};

#endif
