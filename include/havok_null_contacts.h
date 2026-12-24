// If either body has collision response type 3, the pair uses the world's shared manager
// that discards all contacts.
#ifndef HAVOK_NULL_CONTACTS_H
#define HAVOK_NULL_CONTACTS_H

#include "havok_reference_base.h"

// The embedded manager has a five-entry virtual table at 0x413894.
class c_havok_null_contact_manager : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x1d)

	c_havok_null_contact_manager() : c_havok_reference_base(count_untouched) {}
	virtual short havok_null_contact_manager_add(long a, long b, long input, long point);
	virtual void slot_2(long) {}
	virtual void slot_3(long, long, long, long) {}
	virtual void slot_4() {}
};

// havok_world_register_contact_factories installs this factory with its manager at offset 8.
class c_havok_null_contact_factory : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(4)

	virtual ~c_havok_null_contact_factory();
	virtual c_havok_null_contact_manager *havok_get_null_contact_manager(long a, long b, long dispatcher);

	c_havok_null_contact_manager manager;
};

#endif
