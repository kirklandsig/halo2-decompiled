// @flags /O2 /GL-
// Havok (third-party physics library): handing back an id when one is held,
// then destroying itself through the first virtual slot.

#include "single_contact_pair.h"

// @retail 0x2f0070
void class_2f0070::function_2f0070()
{
	unsigned short held = id;
	if (held != 0xffff)
	{
		owner->release_id(held);
	}
	slot0(1);
}
