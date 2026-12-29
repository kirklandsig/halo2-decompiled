// @flags /O2 /GL-
// The null contact manager discards the contact but returns a valid ID of zero.
// Agents treat only k_physlib_contact_id_none (0xffff) as a refusal.
// The pair uses this manager if either body requests that contacts be ignored (response type 3).
#include "physlib_null_contacts.h"

// @retail 0x30c3a0
short c_physlib_null_contact_manager::physlib_null_contact_manager_add(long body_a, long body_b, long input, long point)
{
	return 0;
}

// @retail 0x30c3b0 deleting c_physlib_null_contact_manager
