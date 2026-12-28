/* A contact factory makes the contact manager for a pair of bodies, the object that handles their contacts.
   The world chooses a factory from both bodies' response types. Ignoring contacts takes precedence
   over reporting them, and reporting alone takes precedence over keeping the bodies apart. */

#ifndef HAVOK_CONTACT_FACTORIES_H
#define HAVOK_CONTACT_FACTORIES_H

#include "havok_reference_base.h"
#include "havok_contact_response.h"

/* Both factories share the deleting destructor of c_havok_null_contact_manager in the original. */
class c_havok_simple_contact_manager;
class c_havok_contact_constraint_manager;
struct s_havok_contact_entity_body;

/* Creates a manager that reports contacts without a constraint.
   Creation takes the two entities and ignores input. */
class c_havok_simple_contact_factory : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_contact_manager_memory_class)

	c_havok_simple_contact_factory(void *owner);
	virtual c_havok_simple_contact_manager *havok_simple_contact_manager_create(
		s_havok_contact_entity_body const *first, s_havok_contact_entity_body const *second, void const *input);

	void *owner; // World shared by the managers
};

/* Creates a manager with a constraint on the two entities. Creation ignores input. */
class c_havok_contact_constraint_factory : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_contact_manager_memory_class)

	c_havok_contact_constraint_factory(void *owner);
	virtual c_havok_contact_constraint_manager *create(
		s_havok_contact_entity_body const *first, s_havok_contact_entity_body const *second, void const *input);
	/* The purpose of this empty factory callback is unknown. */
	virtual void empty_factory_callback() {}

	void *owner; // World shared by the managers
};

class c_havok_contact_factory_table;

/* The world as the registration of its contact factories sees it.
   Every pair starts with the world's default factory. Registration replaces the rows and
   columns for the three response types in havok_contact_response.h. */
class c_havok_pair_factory_setup
{
public:
	char unknown0[0xc8];
	c_havok_contact_factory_table *table;

	void havok_world_register_contact_factories();
};

#endif
