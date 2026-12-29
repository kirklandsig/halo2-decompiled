// @flags /O2 /Gr
// When a map loads, the game constructs its collision shapes in place in the tag data.

#include "tag_groups.h"
#include "layout_checks.h"
#include "object_tag_definitions.h"
#include "vehicle_tag_definition.h"
#include "base_definitions.h"
#include "globals.h"
#include "map_physics_shapes.h"
#include "map_tags_and_load_progress.h"
#include "collision_model_shapes.h"
#include "vehicle_sphere_shapes.h"
#include "physics_model_shapes.h"
#include "physics_part_tables.h"

// Walks the tags of the loaded map and constructs their collision shapes in place.
// The tags already hold the geometry. Construction makes the shapes usable in the tag's own memory.
// It installs their virtual functions and connects shapes that refer to each other.
// The physics settings of bipeds and creatures hold the same sphere and capsule tables, which s_tag_shape_table shows.
// Collision models, physics models and vehicles each have their own shape layout.
// For physics models, false selects initial construction, which replaces shape keys with pointers.
// @retail 0x11c840
void map_construct_physics_shapes()
{
	s_tag_iterator iterator;
	iterator.next_index = 0;
	iterator.group_tag = NONE;
	long tag_index = cache_list_find_next(&iterator);
	while (tag_index != NONE)
	{
		switch (g_tag_instances[(short)tag_index].group_tag)
		{
		case _tag_code_biped:
			((s_tag_shape_table *)&((s_biped_definition *)
				g_tag_instances[tag_index & k_tag_index_mask].bytes)->biped.physics)->construct_shapes();
			break;
		case _tag_code_collision_model:
			collision_model_construct_shapes(tag_index);
			break;
		case _tag_code_creature:
			((s_tag_shape_table *)&((s_creature_definition *)
				g_tag_instances[tag_index & k_tag_index_mask].bytes)->physics)->construct_shapes();
			break;
		case _tag_code_physics_model:
			physics_model_construct_shapes(tag_index, false);
			break;
		case _tag_code_vehicle:
			vehicle_construct_sphere_shapes(
				&((s_vehicle_tag_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->physics);
			break;
		}
		tag_index = cache_list_find_next(&iterator);
	}
}
