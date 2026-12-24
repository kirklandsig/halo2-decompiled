// @flags /O2 /GL-
// Havok (third-party physics library): handing back the id of every active
// entry, then destroying itself through the first virtual slot.

class c_havok_multiray_cleanup_owner
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void release_id(unsigned long id) = 0;
};

struct s_havok_multiray_cleanup_entry
{
	bool active;
	char field_1;
	unsigned short id;
};

#include "ray_part_queries.h"


// Hands back the contact id of every ray that holds one and deletes the agent.
// @retail 0x2f8970
void c_havok_multiray_cleanup_view::havok_multiray_convex_agent_cleanup()
{
	int entry_count = count;
	for (int i = 0; i < entry_count; i++)
	{
		s_havok_multiray_cleanup_entry *entry = &entries[i];
		if (entry->active)
		{
			owner->release_id(entry->id);
		}
	}
	slot0(1);
}
