// @flags /O2 /GL-
// The shape list agent cleans up each child agent before destroying itself and freeing its storage.
// The shared empty agent ignores the cleanup call.

#include "physlib_shape_list_agent.h"

// This view skips the destructor and four query slots to reach cleanup.
class c_physlib_shape_list_releasable_child
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void cleanup() = 0;
};

// @retail 0x2eda00
void c_physlib_shape_list_cleanup_view::physlib_shape_list_agent_cleanup()
{
	for (int i = 0; i < child_count; i++)
	{
		children[i]->cleanup();
	}
	deleting_destructor(k_physlib_destroy_free_storage_flag);
}
