// @flags /O2 /Ob1 /Gr /GL-
#include "base_definitions.h"
#include "globals.h"
#include "contact_rule_filter.h"

class c_havok_collision_filter_base;
void havok_filter_destroy_bases(c_havok_collision_filter_base *arg_0);

class c_havok_game_filter_view;

/* the object's three bases each reach its deleting destructor (havok_game_filter_destroy)
   through slot 0 of their vtable: the bases at +0xc and +0x10 through the
   compiler's this-adjustor thunks (0x1c58d0, 0x1c58e0) */
class c_havok_filter_storage
{
public:
 virtual c_havok_game_filter_view *havok_game_filter_destroy(dword arg_0) { return 0; }
 word allocation_size;
 dword field_8;
};

class c_havok_collection_filter_view
{
public:
 virtual c_havok_game_filter_view *havok_game_filter_destroy(dword arg_0) { return 0; }
};

class c_havok_ray_filter_view
{
public:
 virtual c_havok_game_filter_view *havok_game_filter_destroy(dword arg_0) { return 0; }
};

class c_havok_game_filter_view : public c_havok_filter_storage, public c_havok_collection_filter_view, public c_havok_ray_filter_view
{
public:
 c_havok_game_filter_view *havok_game_filter_destroy(dword arg_0);
};

// The explicit filter view performs the same sized release as the native slot.
c_havok_game_filter_view *c_havok_game_filter_view::havok_game_filter_destroy(dword arg_0)
{
 ((pair_filter_base *)this)->pair_filter_base::~pair_filter_base();
 if (arg_0 & 1) g_havok_memory_allocator->allocate((long)this, allocation_size, 0x22);
 return this;
}

// The primary table at 0x4555ec and both secondary tables use these entries.
// @retail 0x1c3410 deleting c_havok_bsp_collision_filter
// @retail 0x1c58d0 adjustor c_havok_bsp_collision_filter 0xc
// @retail 0x1c58e0 adjustor c_havok_bsp_collision_filter 0x10
