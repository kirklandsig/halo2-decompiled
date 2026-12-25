// @flags /O2 /GL-

#include "havok_contact_factories.h"

// The factory starts with one reference and saves the world for the managers it creates.
// @retail 0x319080
c_havok_contact_constraint_factory::c_havok_contact_constraint_factory(void *owner)
	: owner(owner)
{
}
