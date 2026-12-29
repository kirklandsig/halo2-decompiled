/* The contact manager that discards all contacts, and the factory that gives it to pairs of bodies.
   A pair uses it if either body has the response type _contact_response_ignore (3) of
   physlib_contact_response.h. All such pairs in the world share one manager. */

#ifndef PHYSLIB_NULL_CONTACTS_H
#define PHYSLIB_NULL_CONTACTS_H

#include "physlib_reference_base.h"

/* The manager that takes the contacts of a pair and does nothing with them. The factory below owns it. */
class c_physlib_null_contact_manager : public c_physlib_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_contact_manager_memory_class)

	c_physlib_null_contact_manager() : c_physlib_reference_base(count_untouched) {}

	/* Ignore the contact and return ID zero. */
	virtual short physlib_null_contact_manager_add(long body_a, long body_b, long input, long point);

	/* Removal, contact processing and cleanup do nothing. The factory owns the manager.
	   c_physlib_simple_contact_manager has the same three operations in the same order. */
	virtual void remove(long) {}
	virtual void processed(long, long, long, long) {}
	virtual void cleanup() {}
};

/* Gives every pair that ignores contacts the one manager that it holds.
   The world installs this factory last so either body's request to ignore contacts wins. */
class c_physlib_null_contact_factory : public c_physlib_referenced_object
{
public:
	/* The number that marks the factory's block for the physics allocator. */
	enum { k_null_factory_memory_class = 4 };
	PHYSLIB_REFERENCED_NEW(k_null_factory_memory_class)

	virtual ~c_physlib_null_contact_factory();

	/* Return the embedded manager regardless of the pair or collision input. */
	virtual c_physlib_null_contact_manager *physlib_get_null_contact_manager(long first, long second,
		long collision_input);

	c_physlib_null_contact_manager manager;
};

#endif
