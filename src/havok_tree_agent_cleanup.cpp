// @flags /O2 /GL-
// Havok: release the kept child agents before deleting their parent.
#include "havok_bounded_pair_agent.h"
#include "havok_tree_agent_filter.h"

inline s_havok_child_agent_entry *end_of(s_havok_child_agent_array &array) { return array.data + array.size; }

// Releases every child agent of a tree shape and then destroys the agent itself.
// @retail 0x2e90b0
void c_havok_bounded_pair_agent::havok_tree_agent_cleanup()
{
	s_havok_child_agent_entry *entry = elements.data;
	s_havok_child_agent_entry *end = end_of(elements);
	while (entry != end)
	{
		if (entry->agent)
		{
			((s_havok_tree_child_agent *)entry->agent)->release();
		}
		++entry;
	}

	delete this;
}
