// @flags /O2 /GL-
// The physics world shares one collision filter between queries and simulation.
// Replacing it updates both the query settings and the copy used during a step.
#include "physlib_default_filter.h"
#include "physlib_reference.h"
#include "physlib_world_view.h"
#include "physlib_world_option.h"
#include "physlib_world_refresh_pairs.h"

class c_physlib_filter_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Replaces the collision filter used by queries and simulation. A null filter restores
// the default, which accepts all pairs and ray tests. The refresh option applies the
// change to existing collision pairs and query volume overlaps.
// The group filter and the default filter have the same layout for the reference count
// and the four collision interfaces. The cast lets the world use that layout.
// A supplied group filter keeps its own collision rules.
// @retail 0x310900
void c_physlib_world::physlib_world_set_collision_filter(c_physlib_collision_group_filter *filter, s_physlib_world_option refresh)
{
	c_physlib_default_collision_filter *replacement = (c_physlib_default_collision_filter *)filter;
	if (replacement == 0)
	{
		replacement = new c_physlib_default_collision_filter;
	}
	else
	{
		replacement->reference_count++;
	}
	c_physlib_default_collision_filter *old = collision_filter;
	old->reference_count--;
	if (old->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			// Slot 0 runs the deleting destructor without a null check to match the original's code.
			((c_physlib_filter_disposer *)old)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
	// The world owns one reference. Both collision inputs point to the filter's collection interface.
	collision_filter = replacement;
	collision_input->filter = replacement;
	step_collision_filter = collision_filter;
	if (refresh.is_enabled)
	{
		((c_physlib_world_pair_refresher *)this)->physlib_world_refresh_collision_pairs();
	}
}
