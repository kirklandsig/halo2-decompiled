// @flags /O2 /GL-
// Havok (third-party physics library): handing back an id when one is held,
// then destroying itself through the first virtual slot.

#include "single_contact_pair.h"

// Hands back the contact id if the agent holds one and deletes the agent.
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
