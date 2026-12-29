// @flags /O2 /GL-
// A collision agent tests one pair of shapes and manages their contacts. An agent that keeps at most one contact,
// such as the one for a sphere and a capsule, returns its contact ID to its owner, the contact manager, before
// deleting itself through the first virtual slot.

#include "physlib_shape_type_names.h"
#include "single_contact_pair.h"
#include "physlib_reference.h"

// Release any contact ID the agent holds, then destroy the agent and free its memory.
// An ID of 0xffff means the agent holds no contact.
// @retail 0x2f0070
void c_physlib_single_contact_view::physlib_single_contact_agent_cleanup()
{
	unsigned short held = id;
	if (held != k_physlib_contact_id_none)
	{
		owner->release_id(held);
	}
	destroy(k_physlib_destroy_free_storage_flag);
}
