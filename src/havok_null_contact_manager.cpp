// @flags /O2 /GL-
// Havok (third-party physics library): returns a 16-bit zero and ignores
// its four arguments.
#include "contact_manager_30c3b0.h"

// Returns contact ID zero without storing the proposed contact.
// @retail 0x30c3a0
short c_havok_null_contact_manager::havok_null_contact_manager_add(long arg_0, long arg_1, long arg_2, long arg_3)
{
    return 0;
}

// @retail 0x30c3b0 deleting c_havok_null_contact_manager
