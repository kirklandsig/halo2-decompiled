// @flags /O2 /GL-
// The constructor of the factory that makes contact managers with a constraint. Its create function is in
// havok_contact_constraint_lifetime.cpp. The factory for managers that only report contacts is in
// havok_contact_manager_operations.cpp.

#include "havok_contact_factories.h"

// Initializes the factory for managers that keep touching bodies apart.
// The factory starts with one reference and saves the world for the managers it creates.
// @retail 0x319080
c_havok_contact_constraint_factory::c_havok_contact_constraint_factory(void *owner)
	: owner(owner)
{
}
