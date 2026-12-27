/* If either body has collision response type 3, the pair uses the world's shared manager
   that discards all contacts. */

#ifndef HAVOK_NULL_CONTACTS_H
#define HAVOK_NULL_CONTACTS_H

#include "havok_reference_base.h"

/* The factory owns this manager for all pairs that ignore contacts. */
class c_havok_null_contact_manager : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_contact_manager_memory_class)

	c_havok_null_contact_manager() : c_havok_reference_base(count_untouched) {}

	/* Ignore the contact and return ID zero. */
	virtual short havok_null_contact_manager_add(long body_a, long body_b, long input, long point);

	/* Removal, contact processing and cleanup do nothing. The factory owns the manager.
	   c_havok_simple_contact_manager has the same three operations in the same order. */
	virtual void remove(long) {}
	virtual void processed(long, long, long, long) {}
	virtual void cleanup() {}
};

/* The world installs this factory last so either body's request to ignore contacts wins. */
class c_havok_null_contact_factory : public c_havok_referenced_object
{
public:
	enum { k_null_factory_memory_class = 4 };
	HAVOK_REFERENCED_NEW(k_null_factory_memory_class)

	virtual ~c_havok_null_contact_factory();

	/* Return the embedded manager regardless of the pair or collision input. */
	virtual c_havok_null_contact_manager *havok_get_null_contact_manager(long first, long second, long collision_input);

	c_havok_null_contact_manager manager;
};

#endif
