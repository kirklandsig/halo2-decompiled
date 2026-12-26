// @flags /O2 /GL-
// The world replaces the filter that selects pairs for a first-contact time search.
// It consults this filter when adding a pair or rebuilding its collision agent on waking.

#include "havok_reference.h"

class c_havok_counted_world_filter
{
public:
	// Slot 0 calls the deleting destructor.
	virtual void destroy(unsigned int flags) = 0;

	unsigned short size_and_flags;
	unsigned short reference_count;
};

class c_havok_world
{
public:
	char field_0[0x250];
	c_havok_counted_world_filter *held;

	void havok_world_set_pair_filter(unsigned char *filter);
};

// The caller supplies a nonnull filter. Taking its reference first keeps the filter alive
// if the caller installs the same one again.
// @retail 0x30c1a0
void c_havok_world::havok_world_set_pair_filter(unsigned char *filter)
{
	c_havok_counted_world_filter *replacement = (c_havok_counted_world_filter *)filter;
	replacement->reference_count++;
	c_havok_counted_world_filter *old = held;
	old->reference_count--;
	if (old->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			old->destroy(1);
		}
	}
	held = replacement;
}
