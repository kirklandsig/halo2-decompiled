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

struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long datum_index;
	long next_index;
	long group_tag;
};

struct s_physics_transformed_sphere;
struct s_physics_capsule_element;

// The shape constructors use the first three blocks of the movement settings.
struct s_part_table
{
	byte unknown00[0x20];
	long pair_a_count;
	s_physics_transformed_sphere *pairs_a;
	long single_count;
	s_physics_capsule_element *singles;
	long pair_b_count;
	s_physics_transformed_sphere *pairs_b;

	void construct_shapes();
};

CHECK_OFFSET(s_part_table, pairs_a, 0x24);
CHECK_OFFSET(s_part_table, singles, 0x2c);
CHECK_OFFSET(s_part_table, pairs_b, 0x34);

// Biped and creature tags share the sphere and capsule tables. The creature table starts at physics_flags.
// @retail 0x11c840
void map_construct_physics_shapes()
{
	s_tag_iterator iterator;
	iterator.next_index = 0;
	iterator.group_tag = NONE;
	long tag_index = cache_list_find_next(&iterator);
	while (tag_index != NONE)
	{
		switch (*(dword *)g_tag_instances[(short)tag_index].group_and_index)
		{
		case _tag_code_biped:
			((s_part_table *)(g_tag_instances[tag_index & 0xffff].bytes +
				(long)offsetof(s_biped_definition, biped.physics)))->construct_shapes();
			break;
		case _tag_code_collision_model:
			collision_model_construct_shapes(tag_index);
			break;
		case _tag_code_creature:
			((s_part_table *)(g_tag_instances[tag_index & 0xffff].bytes +
				(long)offsetof(s_creature_definition, physics_flags)))->construct_shapes();
			break;
		case _tag_code_physics_model:
			physics_model_construct_shapes(tag_index, false);
			break;
		case _tag_code_vehicle:
			vehicle_construct_sphere_shapes(g_tag_instances[tag_index & 0xffff].bytes +
				(long)offsetof(s_vehicle_tag_definition, physics));
			break;
		}
		tag_index = cache_list_find_next(&iterator);
	}
}
