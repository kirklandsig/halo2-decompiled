// @flags /O2 /GL-
// Slot 5 cleans up each child agent. The shared empty agent ignores that call.
// Slot 0 then destroys the list agent and frees its storage.

#include "havok_shape_list_agent.h"

class c_havok_shape_list_releasable_child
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
void c_havok_shape_list_cleanup_view::havok_shape_list_agent_cleanup()
{
	for (int i = 0; i < child_count; i++)
	{
		children[i]->cleanup();
	}
	slot0(1);
}
