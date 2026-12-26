// @flags /O2 /Ob1 /Gr /GL-
// The game collision filter has three destruction paths, through its reference-counted
// base and through the two collection interfaces.
#include "base_definitions.h"
#include "globals.h"
#include "contact_rule_filter.h"
#include "havok_collision_cleanup.h"

#define k_havok_destroy_free_storage_flag 1

enum
{
	_havok_allocation_tag_collision = 0x22
};

class c_havok_game_filter_view;

/* These views show only the destruction entries. The two secondary entries adjust
   pointers at offsets 0xc and 0x10 back to the start of the filter. */
class c_havok_filter_storage
{
public:
	virtual c_havok_game_filter_view *havok_game_filter_destroy(dword delete_flags) { return 0; }
	word allocation_size;
	dword field_8;
};

class c_havok_collection_filter_view
{
public:
	virtual c_havok_game_filter_view *havok_game_filter_destroy(dword delete_flags) { return 0; }
};

class c_havok_ray_filter_view
{
public:
	virtual c_havok_game_filter_view *havok_game_filter_destroy(dword delete_flags) { return 0; }
};

class c_havok_game_filter_view : public c_havok_filter_storage, public c_havok_collection_filter_view, public c_havok_ray_filter_view
{
public:
	c_havok_game_filter_view *havok_game_filter_destroy(dword delete_flags);
};

// Bit zero requests release of the storage using the size saved in the filter.
c_havok_game_filter_view *c_havok_game_filter_view::havok_game_filter_destroy(dword delete_flags)
{
	((pair_filter_base *)this)->pair_filter_base::~pair_filter_base();
	if (delete_flags & k_havok_destroy_free_storage_flag)
	{
		g_havok_memory_allocator->release_block((long)this, allocation_size, _havok_allocation_tag_collision);
	}
	return this;
}

// The primary table at 0x4555ec and both secondary tables use these entries.
// @retail 0x1c3410 deleting c_havok_bsp_collision_filter
// @retail 0x1c58d0 adjustor c_havok_bsp_collision_filter 0xc
// @retail 0x1c58e0 adjustor c_havok_bsp_collision_filter 0x10
