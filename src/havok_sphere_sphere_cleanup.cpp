// @flags /O2 /GL-
// Havok (third-party physics library): handing back an id when one is held,
// then destroying itself through the first virtual slot.

#include "sphere_pair_2ef970.h"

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
