// @flags /O2 /GL- /GX
// The dispatcher groups shape types that can share collision handlers.
// It also holds a reference to each response object in its table.

#include "havok_agent_table.h"
#include "havok_dispatcher_type_hierarchy.h"

enum
{
	k_havok_response_type_count = 8
};

enum e_havok_shape_type
{
	_havok_shape_type_convex = 1,
	_havok_shape_type_collection = 2,
	_havok_shape_type_tree = 3,
	_havok_shape_type_sphere = 4,
	_havok_shape_type_triangle = 5,
	_havok_shape_type_box = 6,
	_havok_shape_type_capsule = 7,
	_havok_shape_type_convex_hull = 8,
	_havok_shape_type_list = 10,
	_havok_shape_type_triangle_collection = 11,
	_havok_shape_type_height_field = 13,
	_havok_shape_type_sampled_height_field = 14,
	_havok_shape_type_sphere_rep = 16,
	_havok_shape_type_plane = 18,
	_havok_shape_type_mopp = 19,
	_havok_shape_type_convex_sweep = 23
};

// Each occupied slot releases one reference, even when several slots share an object.
// @retail 0x2e6160 deleting
// @retail 0x2e6080
s_havok_collision_dispatcher::~s_havok_collision_dispatcher()
{
	for (int i = 0; i < k_havok_response_type_count; i++)
	{
		for (int j = 0; j < k_havok_response_type_count; j++)
		{
			c_sized_reference_base *object = response_objects[i][j];
			if (object)
			{
				object->reference_count--;
				if (object->reference_count == 0)
				{
					delete object;
				}
			}
		}
	}
}

// The default alternatives include convex shapes, collections, trees and height fields.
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

	table->havok_dispatcher_add_alternate_type(_havok_shape_type_convex, _havok_shape_type_sphere_rep);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_plane, _havok_shape_type_height_field);
	table->havok_dispatcher_add_alternate_type(_havok_shape_type_sampled_height_field, _havok_shape_type_height_field);
}
