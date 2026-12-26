/* A contact manager keeps two bodies apart while they touch and notifies listeners as points change. */

#ifndef HAVOK_CONSTRAINT_MANAGER_H
#define HAVOK_CONSTRAINT_MANAGER_H

#include "havok_simple_contact_manager.h"
#include "havok_contact_constraint_sizes.h"
#include "havok_contact_constraints.h"
#include "havok_contact_storage.h"
#include "havok_contact_factories.h"
#include "havok_boolean.h"

/* The manager uses this view of the world to remove its constraint. */
class c_havok_world_constraint_removal_view
{
public:
	char unknown0[0x12c];
	char is_locked;
	/* Returns false if the locked world queues the removal. Otherwise notifies listeners and removes it. */
	hkBool havok_world_remove_constraint(void *constraint);
};

/* Each pair owns one constraint. Its first point adds it to the world and its last removal takes it out. */
class c_havok_contact_constraint_manager : public c_havok_referenced_object
{
public:
	c_havok_world_constraint_removal_view *world;
	long remaining_update_count; // Updates until the next notification, initially one
	c_havok_default_contact_constraint constraint;

	HAVOK_REFERENCED_NEW(k_havok_contact_manager_tag)
	c_havok_contact_constraint_manager(c_havok_world_constraint_removal_view *owner,
		hkEntity *first, hkEntity *second);
	virtual ~c_havok_contact_constraint_manager();
	__forceinline s_havok_contact_constraint_prefix &contacts()
	{
		return *(s_havok_contact_constraint_prefix *)&constraint;
	}

	/* Returns an ID, or 0xffff if more than 250 points already exist or a listener rejects the new one. */
	virtual unsigned short add(s_havok_contact_entity_body const *first,
		s_havok_contact_entity_body const *second,
		void const *input, s_havok_solver_contact_point const *point);

	/* Notifies the world and both bodies before releasing the ID. For the last point, temporarily
	   unlocks the world so the constraint leaves immediately. */
	virtual void remove(unsigned short id);

	/* Refreshes geometry by ID. Notifications skip the smaller of the two bodies' contact delays. */
	virtual void processed(s_havok_contact_entity_body const *first,
		s_havok_contact_entity_body const *second, void const *, void const *collision_output);
	virtual void cleanup() { delete this; }

	/* Both lookups require a live ID. Removal shifts later properties and updates their IDs' slots.
	   The geometry in those slots waits for the next processed call. */
	virtual s_havok_contact_properties *property(unsigned short id);
	virtual s_havok_stored_contact_point *point(unsigned short id);

	/* Appends the live IDs as unsigned shorts in ascending order. */
	virtual void collect(s_havok_growable_array *out) const;
};

#endif
