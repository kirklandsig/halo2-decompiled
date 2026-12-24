#ifndef HAVOK_CONTACT_FACTORIES_H
#define HAVOK_CONTACT_FACTORIES_H
// Havok (third-party physics library): the two factories that make the contact manager of a pair of colliding
// bodies. owner is the world they were made for. Their memory has the usage tag 0x1d, and in the original
// they share the deleting destructor of c_havok_null_contact_manager.
#include "havok_reference_base.h"

class c_havok_simple_contact_manager;
class c_havok_contact_constraint_manager;
struct s_havok_contact_entity_body;

// Makes managers that only report contacts.
class c_havok_simple_contact_factory : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x1d)

	c_havok_simple_contact_factory(void *owner);
	virtual c_havok_simple_contact_manager *havok_simple_contact_manager_create(
		s_havok_contact_entity_body const *first, s_havok_contact_entity_body const *second, void const *input);

	void *owner;
};

// Makes managers whose contact constraint also keeps the bodies apart.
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
