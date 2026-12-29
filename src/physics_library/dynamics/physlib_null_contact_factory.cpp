// @flags /O2 /GL-
// The factory supplies a single null contact manager for all body pairs in which either body ignores contacts.

#include "physlib_null_contacts.h"

// Return the same null contact manager for every pair of bodies.
// The contact factory and agent constructor receive the same collision input, whose first field points to the dispatcher.
// The manager lives inside the factory at byte offset 8.
// @retail 0x30c720
c_physlib_null_contact_manager *c_physlib_null_contact_factory::physlib_get_null_contact_manager(long first, long second, long collision_input)
{
	return &manager;
}
