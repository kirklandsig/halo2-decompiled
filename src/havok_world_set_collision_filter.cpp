// @flags /O2 /GL-
// The physics world shares one collision filter between queries and simulation.
// Replacing it updates both the query settings and the copy used during a step.
#include "havok_default_filter.h"
#include "havok_reference.h"

class c_havok_collision_group_filter;

struct s_havok_world_option
{
	byte is_enabled;
};

class c_havok_filter_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

struct s_havok_collision_filter_slot
{
	long field_0;
	c_havok_collection_collision_filter *filter;
};

class c_havok_world_pair_refresher
{
public:
	void havok_world_refresh_collision_pairs();
};

class c_havok_world
{
public:
	char unknown0[0xcc];
	s_havok_collision_filter_slot *collision_input;
	c_havok_default_collision_filter *collision_filter;
	char unknownd4[0x144 - 0xd4];
	c_havok_collection_collision_filter *step_collision_filter;

	void havok_world_set_collision_filter(c_havok_collision_group_filter *filter, s_havok_world_option refresh);
};

// A null filter restores the default, which accepts all pairs and ray tests. The refresh
// option applies the change to existing collision pairs and query volume overlaps.
// @retail 0x310900
void c_havok_world::havok_world_set_collision_filter(c_havok_collision_group_filter *filter, s_havok_world_option refresh)
{
	c_havok_default_collision_filter *replacement = (c_havok_default_collision_filter *)filter;
	if (replacement == 0)
	{
		replacement = new c_havok_default_collision_filter;
	}
	else
	{
		replacement->reference_count++;
	}
	c_havok_default_collision_filter *old = collision_filter;
	old->reference_count--;
	if (old->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			// Slot 0 runs the deleting destructor without a null check to match the original's code.
			((c_havok_filter_disposer *)old)->destroy(1);
		}
	}
	// The world owns one reference. Both collision inputs point to the filter's collection interface.
	collision_filter = replacement;
	collision_input->filter = replacement;
	step_collision_filter = collision_filter;
	if (refresh.is_enabled)
	{
		((c_havok_world_pair_refresher *)this)->havok_world_refresh_collision_pairs();
	}
}
