// @flags /O2 /GL-
// Slot 5 cleans up the child agent. Slot 0 with flag 1 then destroys and frees the transform agent.

#include "havok_transform_agent.h"

class c_havok_releasable_child
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void cleanup() = 0;
};

// @retail 0x2ecc60
void c_havok_single_child_owner::havok_transform_agent_cleanup()
{
	object->cleanup();
	slot0(1);
}
