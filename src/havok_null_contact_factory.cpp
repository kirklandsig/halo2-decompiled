// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of the member
// at offset 8; its three arguments are unused.

#include "contact_manager_30c3b0.h"

// Returns the same embedded null contact manager for every body pair.
// @retail 0x30c720
c_havok_null_contact_manager *c_havok_null_contact_factory::havok_get_null_contact_manager(long arg_0, long arg_1, long arg_2)
{
    return &field_8;
}
