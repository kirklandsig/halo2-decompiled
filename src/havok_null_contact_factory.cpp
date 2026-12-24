// @flags /O2 /GL-
// The factory shares one null contact manager among all body pairs. It ignores both bodies
// and the collision input.

#include "havok_null_contacts.h"

// The manager lives inside the factory at byte offset 8.
// @retail 0x30c720
c_havok_null_contact_manager *c_havok_null_contact_factory::havok_get_null_contact_manager(long first, long second, long input)
{
    return &manager;
}
