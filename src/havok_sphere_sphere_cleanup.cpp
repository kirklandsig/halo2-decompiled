// @flags /O2 /GL-
// The sphere pair agent returns its contact ID to the owner before freeing itself.
// An ID of 0xffff means the agent holds no contact.

#include "sphere_pair_agent.h"

// @retail 0x2ef940
void c_havok_sphere_pair_agent::cleanup()
{
	unsigned short held = id;
	if (held != 0xffff)
	{
		owner->release_id(held);
		id = 0xffff;
	}
	slot0(1);
}
