// Tests a weapon and arms with more bones than the 64 that the game keeps places for in first person, where a player sees
// their own hands. The model of the weapon, the model of the arms and the weapon's animations each have bones, and the game
// finds a bone of a model in the animations by its name. What is too much is left out as the level is loaded.
// When the animations fill all 64 places, a bone they lack can hang on a parent already mapped.
// @with src/animation/animation_graph_lookups.cpp src/cameras/first_person_users.cpp

#include "../../../src/maps/map_tags_and_load_progress.cpp"
#include "made_level.h"
#include "../../../include/cameras/first_person_storage.h"
#include "../../../include/base/math/matrix4x3.h"
#include "../../../include/animation/scratch_pose.h"
#include "../../../include/base/math/value_limits.h"

enum { ROOM = MAXIMUM_FIRST_PERSON_NODES };

void first_person_nodes_remap(transform4x3f const *base, transform4x3f *model_nodes, long model_node_capacity,
	transform4x3f const *nodes, long const *node_map, long render_model_index);

/* No bone is turned here, so to go from one to the next only adds their places. */
void __stdcall matrix4x3_from_rigid_transform(transform4x3f *out, rigid_transform_scaled const *orientation)
{
	out->position = orientation->position;
}
int __fastcall matrix4x3_concatenate(transform4x3f const *outer, transform4x3f const *inner, transform4x3f *result)
{
	result->position.x = outer->position.x + inner->position.x;
	return 0;
}

static s_render_model_tag_view const *drawn;
static s_graph_tag const *graph;
static long *node_map;

/* Makes a model and animations with this many bones each. The model's bones have the names of the last ones of the
   animations or, if the model has more, all of these and names of its own. */
static void make_named_bones(long drawn_count, long animated_count)
{
	make_bones(MADE_BONES);
	made_data.model.node_count = 1;
	made_data.drawn.node_count = drawn_count;
	made_data.graph.node_count = animated_count;
	made_data.bones[drawn_count - 1].first_child_node_index = NONE;
	made_data.graph_bones[animated_count - 1].first_child_index = NONE;
	for (long i = 0; i < MADE_BONES; i++)
	{
		made_data.bones[i].name = i + MAX(animated_count - drawn_count, 0);
		made_data.bones[i].default_translation.x = 0.5f;
		made_data.graph_bones[i].name = i;
	}
}

/* Returns true if the level loads without a message to the player and every model bone gets an entry in the map of
   up to 64 bones. When the animations fill all 64 places, a bone without a match can use its parent's entry. */
static bool is_seen(void)
{
	long count;

	return loads() && player_told == 0 && animation_graph_map_model_nodes(DRAWN_TAG, (s_graph_tag *)graph, &count, node_map) &&
		count == drawn->node_count;
}

/* Tests the weapon: its model and its animations. */
static void test_weapon(void)
{
	made_data.weapon.player_animation_count = 1;
	made_data.weapon.player_animations = in_the_game(made_data.weapon_in_hand);
	made_data.weapon_in_hand[0].render_model_index = DRAWN_TAG;
	made_data.weapon_in_hand[0].animation_graph_index = GRAPH_TAG;

	make_named_bones(ROOM, ROOM);
	limit_check(is_seen() && told == 0 && drawn->node_count == ROOM && graph->node_count == ROOM,
		"a weapon with 64 bones is loaded as it is");
	make_named_bones(ROOM + 1, ROOM + 1);
	limit_check(is_seen() && told > 0 && drawn->node_count == ROOM && graph->node_count == ROOM,
		"of 65 bones 64 stay, and the log says so");
	limit_check(in_the_game(made_data.bones)[ROOM - 1].first_child_node_index == NONE, "the last one leads nowhere");
	make_named_bones(MADE_BONES, MADE_BONES);
	limit_check(is_seen() && drawn->node_count == ROOM && graph->node_count == ROOM, "so it is with 300");

	made_data.weapon.player_animations = NULL;
	limit_check(loads() && told > 0 && player_told == 0 && in_the_game(&made_data.weapon)->player_animation_count == 0,
		"a weapon whose looks in first person are not there has none");
	made_data.weapon.player_animations = in_the_game(made_data.weapon_in_hand);
}

/* Tests a weapon with 20 bones, of which the animations lose the last two. */
static void test_bones_without_animation(void)
{
	static transform4x3f animated[ROOM], placed[ROOM];

	make_named_bones(20, ROOM + 2);
	limit_check(is_seen() && told > 0 && drawn->node_count == 20, "a weapon is seen if only its animations have more");
	limit_check(node_map[17] == ROOM - 1 && node_map[18] == ROOM - 1 && node_map[19] == ROOM - 1,
		"the bones that they lack go with the last one that they have");
	animated[ROOM - 2].position.x = 1.0f;
	animated[ROOM - 1].position.x = 7.0f;
	first_person_nodes_remap(NULL, placed, ROOM, animated, node_map, DRAWN_TAG);
	limit_check(placed[16].position.x == 1.0f && placed[17].position.x == 7.0f, "the others are where the animations have them");
	limit_check(placed[18].position.x == 7.5f && placed[19].position.x == 8.0f, "each of the two is at rest on its parent");

	make_named_bones(20, ROOM - 1);
	made_data.bones[19].name = NONE;
	limit_check(!is_seen() && told == 0 && node_map[19] == NONE,
		"with animations that have lost none, a bone that they lack has no place, as on the console");
}

/* Tests the arms, which the game's common settings name for each kind of character, and a marker on them. */
static void test_arms(void)
{
	s_tag_header_globals *settings = (s_tag_header_globals *)made_data.globals;
	byte const *marked_bone = &in_the_game(made_data.markers)[0].node_index;

	made_data.weapon.player_animation_count = 0;
	make_named_bones(ROOM + 1, ROOM + 1);
	limit_check(loads() && told == 0 && drawn->node_count == ROOM + 1, "a model that nobody sees in first person keeps its bones");
	settings->player_representation_count = 1;
	settings->player_representations = (s_player_representation *)in_the_game(made_data.arms);
	made_data.arms[1] = DRAWN_TAG;
	made_data.drawn.marker_group_count = made_data.marker_groups[0].marker_count = 1;
	made_data.drawn.marker_groups = in_the_game(made_data.marker_groups);
	made_data.marker_groups[0].markers = in_the_game(made_data.markers);
	made_data.markers[0].node_index = ROOM;
	limit_check(loads() && told > 0 && player_told == 0 && drawn->node_count == ROOM, "of 65 bones of the arms 64 stay");
	limit_check(*marked_bone == 0, "a marker on the last one goes to the first");
	made_data.markers[0].node_index = ROOM - 1;
	limit_check(loads() && *marked_bone == ROOM - 1, "one on another bone stays");
}

static void port_test(void)
{
	limit_seconds(20);
	make_level();
	drawn = in_the_game(&made_data.drawn);
	graph = in_the_game(&made_data.graph);
	node_map = (long *)memory_before_a_wall(ROOM * sizeof(long));
	test_weapon();
	test_bones_without_animation();
	test_arms();
}
