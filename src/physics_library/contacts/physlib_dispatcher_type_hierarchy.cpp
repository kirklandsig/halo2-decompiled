// @flags /O2 /GL- /GX
// The dispatcher groups shape types that can share collision handlers.

#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_dispatcher_type_hierarchy.h"

// Registers the default rules for sharing collision handlers between shape types.
// In each call the first type can use the handlers registered for the second type.
// The second types include convex shapes, collections, trees and height fields.
// @retail 0x2e6190
void __cdecl physlib_register_default_alternate_types(s_physlib_collision_dispatcher *table)
{
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_sphere, _physlib_shape_type_convex);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_triangle, _physlib_shape_type_convex);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_box, _physlib_shape_type_convex);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_capsule, _physlib_shape_type_convex);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_convex_hull, _physlib_shape_type_convex);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_convex_sweep, _physlib_shape_type_convex);

	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_triangle_collection,
		_physlib_shape_type_collection);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_list, _physlib_shape_type_collection);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_mopp, _physlib_shape_type_tree);

	// Convex shapes can also use handlers for sphere representations (HK_SHAPE_SPHERE_REP). Planes and sampled
	// height fields can use height field handlers. No registration names either of these two types, so these
	// three calls add no handlers.
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_convex, _physlib_shape_type_sphere_rep);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_plane, _physlib_shape_type_height_field);
	table->physlib_dispatcher_add_alternate_type(_physlib_shape_type_sampled_height_field,
		_physlib_shape_type_height_field);
}
