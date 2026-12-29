// The level's geometry (BSP) supplies the fixed collision body and an optional surface tree.
// Blasts use the tree to find nearby breakable surfaces.

#include "base_definitions.h"
#include "physlib_bsp_references.h"
#include "globals.h"
#include "physlib_shape_collection.h"
#include "physlib_tree_shape.h"
#include "physlib_reference.h"
#include "physics_allocator.h"
#include <new>
#include "physlib_memory_pools.h"
#include "physlib_collision_cleanup.h"
#include "loading_progress.h"
#include "physlib_scenery_map_setup.h"
#include "physlib_bsp_rigid_body.h"

// @flags /O2 /arch:SSE /Gr

struct s_physlib_bsp_collection_base : c_physlib_shape_collection
{
	long user_value;
	s_physlib_bsp_collection_base() { reference_count = 1; user_value = 0; }
};
// The tree shape requires a child collection, but blasts search the tree alone.
// Each key indexes a bounds record in the level's breakable_surface_bounds.
// Asking this collection for a key or a child shape triggers a breakpoint.
class c_physlib_bsp_surface_collection : public s_physlib_bsp_collection_base
{
public:
	virtual long first_key() const { unsupported_query(); }
	virtual dword next_key(dword) const { unsupported_query(); }
	virtual void const *make_shape(dword, void *) const { unsupported_query(); }

	static void operator delete(void *collection)
	{
		g_physlib_memory_allocator->release_block((long)collection,
			((c_physlib_bsp_surface_collection *)collection)->size_and_flags, k_physlib_level_shape_memory_tag);
	}
};
CHECK_SIZE(c_physlib_bsp_surface_collection, 0xc);

PRIVATE __forceinline long physlib_bsp_get_surface_tree()
{
	return g_loaded_level_section->surface_tree_handle;
}

// Creates the BSP's fixed collision body and, when present, its surface tree shape.
// A simulation rebuild skips the scenery map update. The tree shape retains both the surface
// collection and the BSP's tree, so this function can release its own collection reference.
// @retail 0x1c2910
void physlib_bsp_create_structure_shapes()
{
	loading_progress_begin("building havok representation for bsp");
	if (!g_physlib_rebuilding_simulation) physlib_scenery_map_rebuild();
	physlib_bsp_create_fixed_body();

	if (g_loaded_level_section->surface_tree_count > 0)
	{
		// Both blocks carry their allocation size so the destructors can return them to the allocator.
		c_physlib_bsp_surface_collection *surface_collection =
			(c_physlib_bsp_surface_collection *)((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
				(long)sizeof(c_physlib_bsp_surface_collection), k_physlib_level_shape_memory_tag);
		c_physlib_allocator *allocator = (c_physlib_allocator *)g_physlib_memory_allocator;
		surface_collection->size_and_flags = (long)sizeof(c_physlib_bsp_surface_collection);
		surface_collection = new (surface_collection) c_physlib_bsp_surface_collection;

		c_physlib_tree_shape *tree_shape = (c_physlib_tree_shape *)allocator->allocate_block(
			(long)sizeof(c_physlib_tree_shape), k_physlib_level_shape_memory_tag);
		tree_shape->size_and_flags = (long)sizeof(c_physlib_tree_shape);
		tree_shape = new (tree_shape) c_physlib_tree_shape(
			(c_physlib_reference_counted *)surface_collection, physlib_bsp_get_surface_tree());
		g_physlib_bsp_surface_shape = (c_physlib_reference_counted *)tree_shape;
		physlib_reference_remove((c_physlib_reference_counted *)surface_collection);
	}
	loading_progress_end();
}
