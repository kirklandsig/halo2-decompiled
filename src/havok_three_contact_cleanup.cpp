// @flags /O2 /GL-
// The capsule and triangle collision agent returns up to three contact IDs to their
// owner before deleting itself.

#include "havok_capsule_triangle.h"

class c_havok_three_contact_owner
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void release_id(unsigned short id) = 0;
};

// An ID of 0xffff marks an unused contact slot.
// @retail 0x2f2870
void c_havok_three_contact_view::havok_three_contact_agent_cleanup()
{
	for (int i = 0; i < k_capsule_triangle_contact_count; i++)
	{
		unsigned short id = ids[i];
		if (id != k_havok_contact_id_none)
		{
			owner->release_id(id);
		}
	}
	delete this;
}

void c_havok_capsule_triangle_agent::cleanup()
{
	((c_havok_three_contact_view *)this)->havok_three_contact_agent_cleanup();
}
