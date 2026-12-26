// @flags /O2 /GL-
// The null contact manager discards the contact and returns contact ID zero.
// The pair uses this manager if either body requests that contacts be ignored (response type 3).
#include "havok_null_contacts.h"

// @retail 0x30c3a0
short c_havok_null_contact_manager::havok_null_contact_manager_add(long body_a, long body_b, long input, long point)
{
	return 0;
}

// @retail 0x30c3b0 deleting c_havok_null_contact_manager
