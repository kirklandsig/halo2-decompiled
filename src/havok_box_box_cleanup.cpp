// @flags /O2 /GL-
// Havok (third-party physics library): handing back every listed id, then
// destroying itself through the first virtual slot.

#include "manifold_pair_2ef2f0.h"
#include "single_contact_pair.h"

// Hands back the id of every contact in the box manifold and deletes the agent.
// @retail 0x2ef220
void c_havok_box_pair_agent::havok_box_box_agent_cleanup()
{
	for (int i = 0; i < manifold.count; i++)
	{
		owner->release_id(manifold.entries[i].contact_id);
	}
	delete this;
}
