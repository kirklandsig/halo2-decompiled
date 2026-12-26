// @flags /O2 /GL-
// For collision response type 3, the manager ignores both bodies and returns contact ID zero.
#include "havok_null_contacts.h"

// @retail 0x30c3a0
short c_havok_null_contact_manager::havok_null_contact_manager_add(long body_a, long body_b, long input, long point)
{
	return 0;
}

// @retail 0x30c3b0 deleting c_havok_null_contact_manager
