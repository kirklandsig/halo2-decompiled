// @flags /O2 /GL-
// A single-contact agent returns its contact ID to the owner before deleting itself
// through the first virtual slot.

#include "single_contact_pair.h"

// An ID of 0xffff means the agent holds no contact.
// @retail 0x2f0070
void c_havok_single_contact_view::havok_single_contact_agent_cleanup()
{
	unsigned short held = id;
	if (held != 0xffff)
	{
		owner->release_id(held);
	}
	slot0(1);
}
