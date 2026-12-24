// The level BSP supplies the fixed collision body and an optional surface tree for physics queries.

#include "base_definitions.h"
#include "globals.h"
#include "havok_shape_collection.h"
#include "havok_tree_shape.h"
#include "havok_reference.h"
#include <new>
// @flags /O2 /arch:SSE /Gr

struct s_havok_bsp_collection_base : c_havok_shape_collection
{
 long user_value;
 s_havok_bsp_collection_base() { reference_count = 1; user_value = 0; }
};
class c_havok_bsp_surface_collection : public s_havok_bsp_collection_base
{
public:
 virtual long first_key() const { unsupported_query(); }
 virtual dword next_key(dword) const { unsupported_query(); }
 virtual void const *make_shape(dword, void *) const { unsupported_query(); }

 static void operator delete(void *collection)
 {
  g_havok_memory_allocator->allocate((long)collection, ((c_havok_bsp_surface_collection *)collection)->flags, 0x22);
 }
};
class c_havok_block_allocator
{
public:
 virtual void slot0() = 0;
 virtual void slot1() = 0;
 virtual void slot2() = 0;
 virtual void slot3() = 0;

 // This allocator slot takes a block size in bytes and a tag.
 virtual void *havok_shape_create_swept_child(long size, long tag) = 0;
};
extern bool g_havok_rebuilding_simulation;
extern c_havok_reference_counted *g_havok_bsp_surface_shape;
void __stdcall loading_progress_begin(char const *message);
void loading_progress_end();
void havok_scenery_map_rebuild();
void havok_bsp_create_fixed_body();

PRIVATE __forceinline long havok_bsp_get_surface_tree()
{
 return *(long *)((byte *)g_loaded_level_section + 0x208);
}

// A simulation rebuild skips the scenery map update. When the BSP has a surface tree,
// the new tree shape keeps a reference to the surface collection.
// @retail 0x1c2910
void havok_bsp_create_structure_shapes()
{
 loading_progress_begin("building havok representation for bsp");
 if (!g_havok_rebuilding_simulation) havok_scenery_map_rebuild();
 havok_bsp_create_fixed_body();
 if (*(long *)((byte *)g_loaded_level_section + 0x204) > 0)
 {
  c_havok_bsp_surface_collection *surface_collection = (c_havok_bsp_surface_collection *)((c_havok_block_allocator *)g_havok_memory_allocator)->havok_shape_create_swept_child(0xc, 0x22);
  c_havok_block_allocator *allocator = (c_havok_block_allocator *)g_havok_memory_allocator;
  surface_collection->flags = 0xc;
  surface_collection = new (surface_collection) c_havok_bsp_surface_collection;
  c_shape_library_base_a *tree_shape = (c_shape_library_base_a *)allocator->havok_shape_create_swept_child(0x14, 0x22);
  tree_shape->flags = 0x14;
  tree_shape = new (tree_shape) c_shape_library_base_a((c_havok_reference_counted *)surface_collection, havok_bsp_get_surface_tree());
  g_havok_bsp_surface_shape = (c_havok_reference_counted *)tree_shape;
  havok_reference_remove((c_havok_reference_counted *)surface_collection);
 }
 loading_progress_end();
}
