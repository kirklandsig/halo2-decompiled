// @flags /O2 /GL-
// A single-contact agent returns its contact ID to the owner before deleting itself
// through the first virtual slot.

#include "havok_shape_type_names.h"
#include "single_contact_pair.h"
#include "havok_reference.h"

// Release any contact ID the agent holds, then destroy the agent and free its memory.
// An ID of 0xffff means the agent holds no contact.
// @retail 0x2f0070
void c_havok_single_contact_view::havok_single_contact_agent_cleanup()
{
	unsigned short held = id;
	if (held != k_havok_contact_id_none)
	{
		owner->release_id(held);
	}
	destroy(k_havok_destroy_free_storage_flag);
}
