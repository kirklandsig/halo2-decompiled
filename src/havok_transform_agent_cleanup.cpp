// @flags /O2 /GL-
// Havok releases the child agent before destroying and freeing the transform agent that owns it.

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
