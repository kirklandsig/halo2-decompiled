// @flags /O2 /GL-
// The tree agent releases each child agent, then deletes itself and frees the array of entries.
// Releasing the shared empty agent leaves it available to other pairs.
#include "physlib_bounded_pair_agent.h"
#include "physlib_tree_agent_filter.h"

inline s_physlib_child_agent_entry *end_of(s_physlib_child_agent_array &array) { return array.data + array.size; }

// @retail 0x2e90b0
void c_physlib_bounded_pair_agent::physlib_tree_agent_cleanup()
{
	s_physlib_child_agent_entry *entry = elements.data;
	s_physlib_child_agent_entry *end = end_of(elements);
	while (entry != end)
	{
		if (entry->agent)
		{
			((s_physlib_tree_child_agent *)entry->agent)->release();
		}
		++entry;
	}

	delete this;
}
