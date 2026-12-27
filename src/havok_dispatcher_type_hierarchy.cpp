// @flags /O2 /GL- /GX
// The dispatcher groups shape types that can share collision handlers.

#include "havok_shape_type_names.h"
#include "havok_agent_table.h"
#include "havok_dispatcher_type_hierarchy.h"

// Registers the default shape types whose collision handlers other shapes can use.
// These include convex shapes, collections, trees and height fields.
// @retail 0x2e6190
void __cdecl havok_register_default_alternate_types(s_havok_collision_dispatcher *table)
{
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_sphere, _havok_shape_type_convex);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_triangle, _havok_shape_type_convex);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_box, _havok_shape_type_convex);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_capsule, _havok_shape_type_convex);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_convex_hull, _havok_shape_type_convex);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_convex_sweep, _havok_shape_type_convex);

	table->havok_dispatcher_add_alternate_type(_havok_shape_type_triangle_collection, _havok_shape_type_collection);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_list, _havok_shape_type_collection);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_mopp, _havok_shape_type_tree);

	// Convex shapes also use sphere representation handlers. Planes and sampled height fields
	// use the height field handlers.
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_convex, _havok_shape_type_sphere_rep);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_plane, _havok_shape_type_height_field);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_sampled_height_field, _havok_shape_type_height_field);
}
