// @flags /O2 /GL-
// The multiray agent returns all active contact IDs to the contact manager before deleting itself.

enum
{
	k_destructor_free_memory_flag = 1
};

// Only release_id is called here. The first two entries mark the destructor and contact insertion.
class c_havok_multiray_cleanup_owner
{
public:
	virtual void destroy() = 0;
	virtual void add_contact() = 0;
	virtual void release_id(unsigned long id) = 0;
};

// Cleanup reads the validity byte of s_havok_multiray_contact_entry directly as a bool.
struct s_havok_multiray_cleanup_entry
{
	bool valid;
	char unknown1;
	unsigned short id;
};

#include "havok_multiray_agent_views.h"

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
	destroy(k_destructor_free_memory_flag);
}
