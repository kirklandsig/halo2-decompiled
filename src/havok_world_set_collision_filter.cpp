// @flags /O2 /GL-
// Havok (third-party physics library): replacing the world's listener object
// (a new default one when none is given), and refreshing what points at it.
#include "havok_default_filter.h"

bool __cdecl havok_object_is_cache_resident(long value);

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
	c_havok_collection_collision_filter *listener;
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
	s_havok_collision_filter_slot *holder;
	c_havok_default_collision_filter *listeners;
	char unknownd4[0x144 - 0xd4];
	c_havok_collection_collision_filter *listener;

	void havok_world_set_collision_filter(c_havok_collision_group_filter *arg_0, s_havok_world_option arg_1);
};

// Installs the supplied collision filter or a default and optionally refreshes all pairs and volume overlaps.
// @retail 0x310900
void c_havok_world::havok_world_set_collision_filter(c_havok_collision_group_filter *arg_0, s_havok_world_option arg_1)
{
	c_havok_default_collision_filter *replacement = (c_havok_default_collision_filter *)arg_0;
	if (replacement == 0)
	{
		replacement = new c_havok_default_collision_filter;
	}
	else
	{
		replacement->reference_count++;
	}
	c_havok_default_collision_filter *old = listeners;
	old->reference_count--;
	if (old->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			// the deleting destructor, first in the vtable, without the
			// null test `delete` adds
			((c_havok_filter_disposer *)old)->destroy(1);
		}
	}
	listeners = replacement;
	holder->listener = replacement;
	listener = listeners;
	if (arg_1.is_enabled)
	{
		((c_havok_world_pair_refresher *)this)->havok_world_refresh_collision_pairs();
	}
}
