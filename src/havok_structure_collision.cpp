// The level's geometry (BSP) supplies the fixed collision body and an optional surface tree.
// Blasts use the tree to find nearby breakable surfaces.

#include "base_definitions.h"
#include "havok_bsp_references.h"
#include "globals.h"
#include "havok_shape_collection.h"
#include "havok_tree_shape.h"
#include "havok_reference.h"
#include "physics_allocator.h"
#include <new>
#include "havok_memory_pools.h"
#include "havok_collision_cleanup.h"
#include "loading_progress.h"
#include "havok_scenery_map_setup.h"
#include "havok_bsp_rigid_body.h"

// @flags /O2 /arch:SSE /Gr

struct s_havok_bsp_collection_base : c_havok_shape_collection
{
	long user_value;
	s_havok_bsp_collection_base() { reference_count = 1; user_value = 0; }
};
// The tree shape requires a child collection, but blasts search the tree alone.
// Each key indexes a bounds record in the level's breakable_surface_bounds.
// Asking this collection for a key or a child shape triggers a breakpoint.
class c_havok_bsp_surface_collection : public s_havok_bsp_collection_base
{
public:
	virtual long first_key() const { unsupported_query(); }
	virtual dword next_key(dword) const { unsupported_query(); }
	virtual void const *make_shape(dword, void *) const { unsupported_query(); }

	static void operator delete(void *collection)
	{
		g_havok_memory_allocator->release_block((long)collection,
			((c_havok_bsp_surface_collection *)collection)->size_and_flags, k_havok_level_shape_memory_tag);
	}
};
CHECK_SIZE(c_havok_bsp_surface_collection, 0xc);

PRIVATE __forceinline long havok_bsp_get_surface_tree()
{
	return g_loaded_level_section->surface_tree_handle;
}

// Creates the BSP's fixed collision body and, when present, its surface tree shape.
// A simulation rebuild skips the scenery map update. The tree shape retains both the surface
// collection and the BSP's tree, so this function can release its own collection reference.
// @retail 0x1c2910
void havok_bsp_create_structure_shapes()
{
	loading_progress_begin("building havok representation for bsp");
	if (!g_havok_rebuilding_simulation) havok_scenery_map_rebuild();
	havok_bsp_create_fixed_body();

	if (g_loaded_level_section->surface_tree_count > 0)
	{
		// Both blocks carry their allocation size so the destructors can return them to the allocator.
		c_havok_bsp_surface_collection *surface_collection =
			(c_havok_bsp_surface_collection *)((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
				(long)sizeof(c_havok_bsp_surface_collection), k_havok_level_shape_memory_tag);
		c_havok_allocator *allocator = (c_havok_allocator *)g_havok_memory_allocator;
		surface_collection->size_and_flags = (long)sizeof(c_havok_bsp_surface_collection);
		surface_collection = new (surface_collection) c_havok_bsp_surface_collection;

		c_havok_tree_shape *tree_shape = (c_havok_tree_shape *)allocator->allocate_block(
			(long)sizeof(c_havok_tree_shape), k_havok_level_shape_memory_tag);
		tree_shape->size_and_flags = (long)sizeof(c_havok_tree_shape);
		tree_shape = new (tree_shape) c_havok_tree_shape(
			(c_havok_reference_counted *)surface_collection, havok_bsp_get_surface_tree());
		g_havok_bsp_surface_shape = (c_havok_reference_counted *)tree_shape;
		havok_reference_remove((c_havok_reference_counted *)surface_collection);
	}
	loading_progress_end();
}
