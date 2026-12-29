// @flags /O2 /GL-
// The capsule pair and capsule-triangle collision agents use the same cleanup routine.
// It returns up to three contact IDs to their owner and then deletes the agent.

#include "physlib_capsule_triangle.h"

// Only release_id is called through this view of the contact manager.
class c_physlib_three_contact_owner
{
public:
	virtual void destroy() = 0;
	virtual void add_contact() = 0;
	virtual void release_id(unsigned short id) = 0;
};

// Releases each contact ID still in use and deletes the agent.
// An ID of 0xffff marks an unused contact slot.
// @retail 0x2f2870
void c_physlib_three_contact_view::physlib_three_contact_agent_cleanup()
{
	for (int i = 0; i < k_capsule_triangle_contact_count; i++)
	{
		unsigned short id = ids[i];
		if (id != k_physlib_contact_id_none)
		{
			owner->release_id(id);
		}
	}
	delete this;
}

void c_physlib_capsule_triangle_agent::cleanup()
{
	((c_physlib_three_contact_view *)this)->physlib_three_contact_agent_cleanup();
}
