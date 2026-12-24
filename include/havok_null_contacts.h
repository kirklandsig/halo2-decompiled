#ifndef HAVOK_NULL_CONTACTS_H
#define HAVOK_NULL_CONTACTS_H

#include "havok_reference_base.h"

// The contact manager embedded at +8 by havok_world_register_contact_factories has the five slots at 0x413894.
class c_havok_null_contact_manager : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x1d)

	c_havok_null_contact_manager() : c_havok_reference_base(count_untouched) {}
	virtual short havok_null_contact_manager_add(long arg_0, long arg_1, long arg_2, long arg_3);
	virtual void slot_2(long) {}
	virtual void slot_3(long, long, long, long) {}
	virtual void slot_4() {}
};

// The third entry installed by havok_world_register_contact_factories owns its contact manager in place.
class c_havok_null_contact_factory : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(4)

	virtual ~c_havok_null_contact_factory();
	virtual c_havok_null_contact_manager *havok_get_null_contact_manager(long arg_0, long arg_1, long arg_2);

	c_havok_null_contact_manager manager;
};

#endif
