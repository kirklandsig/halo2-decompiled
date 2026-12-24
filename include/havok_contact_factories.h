#ifndef HAVOK_CONTACT_FACTORIES_H
#define HAVOK_CONTACT_FACTORIES_H
// Havok (third-party physics library): two reference-counted objects (vtables
// 0x415060 and 0x41506c) that keep the object they were made for; their
// blocks come from the allocator with tag 0x1d, and their deleting destructor
// is the one 0x30c3b0 shares.
#include "havok_reference_base.h"

class c_havok_simple_contact_manager;
class c_havok_contact_constraint_manager;
struct s_havok_contact_entity_body;

class c_havok_simple_contact_factory : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x1d)

	c_havok_simple_contact_factory(void *owner);
	virtual c_havok_simple_contact_manager *havok_simple_contact_manager_create(
		s_havok_contact_entity_body const *first, s_havok_contact_entity_body const *second, void const *input);

	void *owner;
};

class c_havok_contact_constraint_factory : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x1d)

	c_havok_contact_constraint_factory(void *owner);
	virtual c_havok_contact_constraint_manager *create(s_havok_contact_entity_body const *, s_havok_contact_entity_body const *, void const *);
	virtual void slot_2() {}

	void *owner;
};

#endif
