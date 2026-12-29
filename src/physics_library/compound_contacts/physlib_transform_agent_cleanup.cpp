// @flags /O2 /GL-
// The physics library releases the child agent before destroying and freeing the transform agent that owns it.

#include "physlib_transform_agent.h"

// Only cleanup is called through this view of the child agent.
class c_physlib_releasable_child
{
public:
	virtual void destroy() = 0;
	virtual void get_penetrations() = 0;
	virtual void get_closest_points() = 0;
	virtual void cast_pair() = 0;
	virtual void process_contacts() = 0;
	virtual void cleanup() = 0;
};

// @retail 0x2ecc60
void c_physlib_single_child_owner::physlib_transform_agent_cleanup()
{
	child_agent->cleanup();
	// Slot zero destroys the agent. Flag 1 also frees its storage.
	destroy(1);
}
