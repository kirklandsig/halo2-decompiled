// @flags /O2 /GL-
// Every pair with collision response type 3 on either side shares the factory's embedded manager.

#include "havok_null_contacts.h"

// The manager lives inside the factory at byte offset 8.
// @retail 0x30c720
c_havok_null_contact_manager *c_havok_null_contact_factory::havok_get_null_contact_manager(long first, long second, long collision_input)
{
	return &manager;
}
