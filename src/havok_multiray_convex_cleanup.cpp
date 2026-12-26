// @flags /O2 /GL-
// The multiray agent returns all active contact IDs to the contact manager before deleting itself.

enum
{
	k_destructor_free_memory_flag = 1
};

class c_havok_multiray_cleanup_owner
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void release_id(unsigned long id) = 0;
};

// Cleanup reads the validity byte of s_havok_multiray_contact_entry directly as a bool.
struct s_havok_multiray_cleanup_entry
{
	bool valid;
	char unknown1;
	unsigned short id;
};

#include "ray_part_queries.h"

// @retail 0x2f8970
void c_havok_multiray_cleanup_view::havok_multiray_convex_agent_cleanup()
{
	int entry_count = count;
	for (int i = 0; i < entry_count; i++)
	{
		s_havok_multiray_cleanup_entry *entry = &entries[i];
		if (entry->valid)
		{
			owner->release_id(entry->id);
		}
	}
	slot0(k_destructor_free_memory_flag);
}
