#ifndef HAVOK_CONSTRAINT_MANAGER_H
#define HAVOK_CONSTRAINT_MANAGER_H
// Havok (third-party physics library): the manager of the contact points between two bodies. It holds their
// contact constraint, adds, refreshes and removes points by id, and tells the listeners about them.
#include "havok_simple_contact_manager.h"
#include "havok_constraint_aggregate.h"
#include "havok_contact_constraints.h"
#include "havok_contact_storage.h"

class hkBool
{
public:
	hkBool() {}
	char m_bool;
};

// the world, as far as the manager needs it to take its constraint out again
class c_havok_component_removal_view
{
public:
	char unknown0[0x12c];
	char is_locked;
	hkBool havok_world_remove_constraint(void *entry);
};

// remaining_update_count is the number of updates until the listeners hear of the refreshed points again.
class c_havok_contact_constraint_manager : public c_havok_referenced_object
{
public:
	c_havok_component_removal_view *world;
	long remaining_update_count;
	c_havok_default_contact_constraint constraint;
	REFERENCED_NEW_2D88A0(0x1d)
	c_havok_contact_constraint_manager(c_havok_component_removal_view *, hkEntity *, hkEntity *);
	virtual ~c_havok_contact_constraint_manager();
	__forceinline s_havok_contact_constraint_prefix &contacts()
	{ return *(s_havok_contact_constraint_prefix *)&constraint; }
	virtual unsigned short add(s_havok_contact_entity_body const *, s_havok_contact_entity_body const *,
		void const *, s_havok_solver_contact_point const *);
	virtual void remove(unsigned short id);
	virtual void processed(s_havok_contact_entity_body const *, s_havok_contact_entity_body const *, void const *, void const *);
	virtual void cleanup() { delete this; }
	virtual s_havok_contact_properties *property(unsigned short id);
	virtual s_havok_stored_contact_point *point(unsigned short id);
	virtual void collect(s_havok_growable_array *out) const;
};
#endif
