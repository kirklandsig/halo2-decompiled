/* A contact manager keeps two bodies apart while they touch and notifies listeners as points change. */

#ifndef HAVOK_CONSTRAINT_MANAGER_H
#define HAVOK_CONSTRAINT_MANAGER_H

#include "havok_simple_contact_manager.h"
#include "havok_contact_constraint_sizes.h"
#include "havok_contact_constraints.h"
#include "havok_contact_factories.h"
#include "havok_boolean.h"
#include "havok_contact_response.h"
#include "havok_growable_array.h"

/* The part of the physics world that removes constraints.
   When its last point goes, the contact manager saves the lock byte, clears it to remove the
   constraint at once, and then restores it. The two files that define the methods of this class
   have views with a typed list at the same offset. */
class c_havok_world_constraint_removal_view
{
public:
	char unknown0[0xfc];
	s_havok_growable_array pending_constraint_removals;
	char unknown108[0x12c - 0x108];
	char is_locked;
	/* Returns true when it notifies listeners and then removes the constraint immediately.
	   A locked world queues the removal and returns false. */
	hkBool havok_world_remove_constraint(void *constraint);
	/* Removes the constraints that were queued while the world was locked. */
	void havok_world_flush_constraint_removals();
};

/* Each pair owns one constraint. Its first point adds it to the world and its last removal takes it out. */
class c_havok_contact_constraint_manager : public c_havok_referenced_object
{
public:
	c_havok_world_constraint_removal_view *world;
	long remaining_update_count; // Updates until the next notification, initially one
	c_havok_default_contact_constraint constraint;

	HAVOK_REFERENCED_NEW(k_havok_contact_manager_memory_class)
	c_havok_contact_constraint_manager(c_havok_world_constraint_removal_view *owner,
		hkEntity *first, hkEntity *second);
	virtual ~c_havok_contact_constraint_manager();
	/* Returns the part of the constraint that adds and removes points in the solver arrays. */
	__forceinline s_havok_contact_constraint_prefix &contacts()
	{
		return *(s_havok_contact_constraint_prefix *)&constraint;
	}

	/* Adds a point, reports it to the world and both bodies, and returns its ID.
	   input points to s_havok_collision_step_state. The bounce distance uses its substep time.
	   Returns k_havok_contact_id_none (0xffff) if more than 250 points already exist
	   or a listener rejects the new one. */
	virtual unsigned short add(s_havok_contact_entity_body const *first,
		s_havok_contact_entity_body const *second,
		void const *input, s_havok_solver_contact_point const *point);

	/* Notifies the world and both bodies before releasing the ID. For the last point, temporarily
	   unlocks the world so the constraint leaves immediately. */
	virtual void remove(unsigned short id);

	/* Copies the new positions and normals into the solver's points by ID on every call.
	   Also notifies the world and both bodies. The smaller of the two bodies' contact delays is the number
	   of calls to skip between notifications, so a delay of zero notifies on every call. */
	virtual void processed(s_havok_contact_entity_body const *first,
		s_havok_contact_entity_body const *second, void const *, void const *collision_output);
	virtual void cleanup() { delete this; }

	/* Returns the properties or geometry of the point identified by id.
	   Both lookups require a live ID. Removal shifts later properties and updates their IDs' slots.
	   The geometry in those slots waits for the next processed call. */
	virtual s_havok_contact_property *property(unsigned short id);
	virtual s_havok_solver_contact_point *point(unsigned short id);

	/* Appends the live IDs as unsigned shorts in ascending order. */
	virtual void collect(s_havok_growable_array *out) const;
};

// What listeners receive about a new contact. They can reject it by setting rejected to
// _contact_event_rejected. receiving_entity is null for the world's listeners. For a body's own
// listeners it is that body.
struct s_havok_constraint_contact_event
{
	unsigned short id;
	c_havok_contact_constraint_manager *manager;
	s_havok_contact_entity_body const *first;
	s_havok_contact_entity_body const *second;
	void *receiving_entity;
	s_havok_solver_contact_point *point;
	s_havok_contact_property *properties;
	float relative_normal_speed; // B's velocity relative to A projected onto the contact normal
	long rejected;
};

#endif
