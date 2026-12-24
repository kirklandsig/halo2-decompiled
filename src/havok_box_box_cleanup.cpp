// @flags /O2 /GL-
// Havok (third-party physics library): the end of the agent kept for a pair of boxes. It gives the ids of the
// contacts it still holds back to the contact manager and deletes itself.

#include "havok_box_manifold.h"
#include "single_contact_pair.h"

// @retail 0x2ef220
void c_havok_box_pair_agent::havok_box_box_agent_cleanup()
{
	for (int i = 0; i < manifold.count; i++)
	{
		owner->release_id(manifold.entries[i].contact_id);
	}
	delete this;
}
