// @flags /O2 /Ob1 /Gr /GL-
// Destroys the physics world's collision filter, c_physlib_bsp_collision_filter in contact_rule_filter.h.
// The filter has three destruction paths, through its reference-counted base and through the two
// collection interfaces. Each of these three has a virtual destructor.
// The game uses the compiler-generated functions marked at the end of this file.
// physlib_game_filter_destroy shows the same steps on views of the filter. Nothing calls it.
#include "base_definitions.h"
#include "globals.h"
#include "contact_rule_filter.h"
#include "physlib_collision_cleanup.h"

class c_physlib_game_filter_view;

/* These views stand for the three bases of the filter that have a destructor. They show only the destruction
   entries. c_physlib_filter_storage is the reference-counted base at the start of the filter.
   c_physlib_collection_filter_view is pair_collection_filter at offset 0xc. c_physlib_ray_collection_filter_view is
   pair_ray_collection_filter at offset 0x10. The two secondary entries adjust pointers at offsets
   0xc and 0x10 back to the start of the filter. */
class c_physlib_filter_storage
{
public:
	virtual c_physlib_game_filter_view *physlib_game_filter_destroy(dword delete_flags) { return 0; }
	word allocation_size;
	dword object_filter_vtable; /* The filter's pair_object_filter interface, which has no destructor. */
};

class c_physlib_collection_filter_view
{
public:
	virtual c_physlib_game_filter_view *physlib_game_filter_destroy(dword delete_flags) { return 0; }
};

class c_physlib_ray_collection_filter_view
{
public:
	virtual c_physlib_game_filter_view *physlib_game_filter_destroy(dword delete_flags) { return 0; }
};

class c_physlib_game_filter_view : public c_physlib_filter_storage, public c_physlib_collection_filter_view, public c_physlib_ray_collection_filter_view
{
public:
	c_physlib_game_filter_view *physlib_game_filter_destroy(dword delete_flags);
};

// Destroys the filter through its base class and returns its address.
// Bit zero requests release of the storage using the size saved in the filter. The address is then no longer valid.
c_physlib_game_filter_view *c_physlib_game_filter_view::physlib_game_filter_destroy(dword delete_flags)
{
	((pair_filter_base *)this)->pair_filter_base::~pair_filter_base();
	if (delete_flags & k_physlib_destroy_free_storage_flag)
	{
		g_physlib_memory_allocator->release_block((long)this, allocation_size, k_physlib_collision_allocation_tag);
	}
	return this;
}

// Destroy c_physlib_bsp_collision_filter and adjust pointers at offsets 0xc and 0x10 back to the start of the filter.
// The primary virtual table at 0x4555ec and both secondary virtual tables use these entries.
// @retail 0x1c3410 deleting c_physlib_bsp_collision_filter
// @retail 0x1c58d0 adjustor c_physlib_bsp_collision_filter 0xc
// @retail 0x1c58e0 adjustor c_physlib_bsp_collision_filter 0x10
