// @flags /O2 /GL-
// Havok (third-party physics library): handing back every listed id, then
// destroying itself through the first virtual slot.

#include "manifold_pair_2ef2f0.h"
#include "single_contact_pair.h"

// @retail 0x2ef220
void manifold_pair_2ef2f0::function_2ef220()
{
	for (int i = 0; i < manifold.count; i++)
	{
		owner->release_id(manifold.entries[i].field_4);
	}
	delete this;
}
