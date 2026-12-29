// @flags /O2 /GL-
// The world replaces the filter that selects pairs for a search for the time of first contact, the moment within
// a step at which two bodies touch. It consults this filter when adding a pair or rebuilding its collision agent
// (the handler for that pair) on waking.

#include "physlib_reference.h"
#include "physlib_world_view.h"

// The filter as its replacement sees it: an object with a reference count and a virtual destructor.
class c_physlib_counted_world_filter
{
public:
	// Slot 0 is the deleting destructor. k_physlib_destroy_free_storage_flag tells it to free the storage too.
	virtual void destroy(unsigned int flags) = 0;

	unsigned short size_and_flags;
	unsigned short reference_count;
};

// Replaces the filter that selects pairs for a search for the time of first contact.
// The caller supplies a nonnull filter. Taking its reference first keeps the filter
// alive if the caller installs the same one again.
// @retail 0x30c1a0
void c_physlib_world::physlib_world_set_pair_filter(c_physlib_world_pair_filter *filter)
{
	c_physlib_counted_world_filter *replacement = (c_physlib_counted_world_filter *)filter;
	replacement->reference_count++;
	c_physlib_counted_world_filter *old = pair_filter;
	old->reference_count--;
	if (old->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)old))
		{
			old->reference_count = 1;
		}
		else
		{
			old->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
	pair_filter = replacement;
}
