// Tests how a level loads with oversized models or broken bone links. The game has room for 255 bones and 16 parts
// per model and walks the bones from the first over the links in the level's data. It drops the surplus as the level is
// loaded. The game fixes invalid links and cycles in the drawn model and its animations. In the object's own model,
// it only removes invalid parent indices. The console plays such a level too if it never uses the model.

#include "../../../src/maps/map_tags_and_load_progress.cpp"
#include "made_level.h"

static long reached;	/* the number of visits from the first bone across all branches, counting repeated visits */

/* Returns true if the game's walks over these bones end and each link on the way leads to a bone that is there. One walk
   goes down from the first bone and has room for 255. The others go up from each bone to one without a parent. */
static bool walks_end(s_render_model_node const *bones, long count)
{
	short waiting[MOST_BONES];
	long waiting_count = 1;

	waiting[0] = 0;
	for (long i = 0; i < waiting_count; i++)
	{
		short next[2] = { bones[waiting[i]].next_sibling_node_index, bones[waiting[i]].first_child_node_index };

		for (long j = 0; j < 2; j++)
		{
			if (next[j] == NONE)
				continue;
			if (next[j] < 0 || next[j] >= count || waiting_count == MOST_BONES)
				return false;
			waiting[waiting_count++] = next[j];
		}
	}
	reached = waiting_count;
	for (long i = 0; i < count; i++)
	{
		long steps = 0;

		for (short bone = (short)i; bone != NONE; bone = bones[bone].parent_node_index)
		{
			if (bone < 0 || bone >= count || steps++ > count)
				return false;
		}
	}
	return true;
}

/* Returns true if the level is loaded with this link changed, the log says so, and the walks over the bones end. */
static bool walks_end_with(short &link, short bone)
{
	short before = link;

	link = bone;
	bool result = loads() && told > 0 && player_told == 0 &&
		walks_end(in_the_game(made_data.bones), in_the_game(&made_data.drawn)->node_count);
	link = before;
	return result;
}

/* Tests what is left of a model with too many bones or parts. */
static void test_what_is_too_much(void)
{
	s_model_tag_view const *model = in_the_game(&made_data.model);
	s_render_model_tag_view const *drawn = in_the_game(&made_data.drawn);

	make_bones(MADE_BONES);
	limit_check(loads() && told > 0 && player_told == 0, "one with 300 bones is loaded too, and the log says so");
	limit_check(model->node_count == MOST_BONES && drawn->node_count == MOST_BONES &&
		in_the_game(&made_data.graph)->node_count == MOST_BONES, "255 of them stay, also in its animations");
	limit_check(walks_end(drawn->nodes, drawn->node_count), "and none of them leads to one that is gone");
	made_data.bones[0].first_child_node_index = MADE_BONES - 1;
	made_data.bones[MADE_BONES - 1].next_sibling_node_index = 1;
	limit_check(loads() && walks_end(drawn->nodes, drawn->node_count) && reached == MOST_BONES,
		"the walk makes 255 visits even when the first child was dropped");
	limit_check(model->physics_model_index == NONE, "it has no physics, whose bodies can hang on the others");
	make_bones(20);
	limit_check(loads() && told == 0 && model->node_count == 20 && model->physics_model_index == 0,
		"one with 20 is loaded as it is");

	make_bones(21);
	made_data.model.node_count = 20;
	limit_check(loads() && told == 0 && drawn->node_count == 21, "so is a model with more bones than its object");
	made_data.drawn.node_count = -1;
	limit_check(loads() && drawn->node_count == 0, "a number below zero counts as none");
	make_bones(20);
	limit_check(is_mended_with(made_data.model.region_count, 17, 16), "of 17 parts 16 stay");
	limit_check(is_mended_with(made_data.drawn.region_count, 17, 16), "also if only what is drawn has them");
	made_data.model.region_count = 3;
	limit_check(loads() && told == 0 && drawn->region_count == 16, "a model can have more parts than its object");
	made_data.model.region_count = k_model_region_limit;
}

/* Tests the looks of the first part. The game picks one as it makes the object and shows the piece that it names. */
static void test_looks(void)
{
	s_model_region_mapping const *part = in_the_game(&made_data.parts[0]);
	s_render_model_region_sections const *drawn_part = in_the_game(&made_data.drawn_parts[0]);
	short &piece = made_data.drawn_looks[0].section_indices[k_render_model_level_count - 1];

	limit_check(loads() && told == 0 && part->permutation_count == 1 && drawn_part->permutation_count == 1,
		"a part with one look is loaded as it is");
	made_data.parts[0].permutations = (s_model_permutation_mapping *)3;
	limit_check(loads() && told > 0 && part->permutation_count == 0, "one whose looks are not there has none");
	made_data.parts[0].permutations = in_the_game(made_data.looks);
	made_data.drawn_parts[0].permutations = NULL;
	limit_check(loads() && told > 0 && drawn_part->permutation_count == 0, "also in what is drawn");
	made_data.drawn_parts[0].permutations = in_the_game(made_data.drawn_looks);
	piece = 1;
	limit_check(loads() && told > 0 && drawn_part->permutation_count == 0,
		"so has one that shows a piece that is not there");
	piece = NONE;
	limit_check(loads() && told > 0 && drawn_part->permutation_count == 0, "also below zero");
	piece = 0;
	made_data.drawn.sections = NULL;
	limit_check(loads() && told > 0 && drawn_part->permutation_count == 0 && in_the_game(&made_data.drawn)->section_count == 0,
		"and one of a model without pieces");
	made_data.drawn.sections = in_the_game(made_data.pieces);
}

/* Tests the links between the bones, of the model that is drawn, its animations and its object. Call it after
   test_what_is_too_much, which leaves 20 bones. */
static void test_links(void)
{
	enum { BONE_BEYOND_THE_LAST = 9000 };

	limit_check(walks_end_with(made_data.bones[19].first_child_node_index, 3),
		"a bone that leads back to an earlier one is cut off");
	limit_check(walks_end_with(made_data.bones[5].next_sibling_node_index, BONE_BEYOND_THE_LAST),
		"so is one that leads to a bone that is not there");
	limit_check(walks_end_with(made_data.bones[5].next_sibling_node_index, -2), "also below zero");
	limit_check(walks_end_with(made_data.bones[5].parent_node_index, BONE_BEYOND_THE_LAST),
		"a parent that is not there gives way to the first bone");
	limit_check(walks_end_with(made_data.bones[5].parent_node_index, 7), "so does one that hangs on its own child's child");
	limit_check(walks_end_with(made_data.bones[0].parent_node_index, 4), "the first bone has no parent");
	limit_check(is_mended_with(made_data.graph_bones[19].first_child_index, 3, NONE),
		"the same holds for the bones of its animations");
	limit_check(is_mended_with(made_data.graph.node_count, MADE_BONES, MOST_BONES), "and for their number");
	made_data.bone_names[7].parent_node_index = BONE_BEYOND_THE_LAST;
	limit_check(loads() && in_the_game(made_data.bone_names)[7].parent_node_index == NONE,
		"and for the bones of its object");
	made_data.bone_names[7].parent_node_index = 6;
}

/* Tests how many blends of bones the game keeps. A model with k_render_model_has_region_nodes_flag
   shares a table of 255 places between bones and blends. The bones come first. With 20 bones, 235 blends fit.
   Other models request space for all their bones and the blends for the selected detail level.
   Call this after test_what_is_too_much, which leaves 20 bones. */
static void test_blends(void)
{
	made_data.blends[0].blend_count = 236;
	limit_check(loads() && told == 0 && in_the_game(made_data.blends)[0].blend_count == 236,
		"236 blends of bones are no trouble where the model gets as much memory as it asks for");
	made_data.drawn.flags = k_render_model_has_region_nodes_flag;
	limit_check(loads() && told > 0 && in_the_game(made_data.blends)[0].blend_count == 235,
		"where the table has 255 places 235 stay");
	made_data.blends[0].blend_count = 235;
	limit_check(loads() && told == 0, "255 bones and blends fit");
	made_data.blends[0].blends = NULL;
	limit_check(loads() && told > 0 && in_the_game(made_data.blends)[0].blend_count == 0,
		"blends that are not there are left out");
	made_data.blends[0].blend_count = 0;
	made_data.drawn.blend_groups = NULL;
	limit_check(loads() && player_told == 0 && in_the_game(&made_data.drawn)->blend_groups->blend_count == 0,
		"so is a list of them that is not there");
	made_data.drawn.blend_groups = in_the_game(made_data.blends);
	made_data.drawn.flags = 0;
}

/* Tests data that lies outside the level's memory. The level is loaded, and what is not there is empty.
   The model, the drawn model and the animations are put 4 bytes before the end of the memory, so each runs past it. */
static void test_what_is_not_there(void)
{
	s_cache_tag_instance const *tags = in_the_game(made_data.tags);
	dword const level_end = (dword)made_memory + LEVEL_ROOM;

	made_data.drawn.nodes = (s_render_model_node *)level_end;
	limit_check(loads() && told > 0 && in_the_game(&made_data.drawn)->node_count == 0,
		"a bone array past the end of the level data counts as empty");
	made_data.drawn.nodes = in_the_game(made_data.bones);
	for (long i = MODEL_TAG; i <= GRAPH_TAG; i++)
		made_data.tags[i].address = (void *)(level_end - 4);
	limit_check(loads() && told > 0 && player_told == 0, "a level is loaded though its model lies outside");
	limit_check(((s_model_tag_view const *)tags[MODEL_TAG].address)->render_model_index == NONE &&
		((s_model_tag_view const *)tags[MODEL_TAG].address)->node_count == 0 &&
		((s_render_model_tag_view const *)tags[DRAWN_TAG].address)->region_count == 0 &&
		((s_graph_tag const *)tags[GRAPH_TAG].address)->node_count == 0, "in its place stands one with nothing in it");
	make_tag(MODEL_TAG, 'hlmt', &made_data.model);
	make_tag(DRAWN_TAG, 'mode', &made_data.drawn);
	make_tag(GRAPH_TAG, 'jmad', &made_data.graph);
	limit_check(is_mended_with(made_data.model.render_model_index, GRAPH_TAG, NONE) &&
		is_mended_with(made_data.model.render_model_index, MADE_TAGS, NONE),
		"a model that names something else to draw draws nothing");
}

static void port_test(void)
{
	limit_seconds(20);
	make_level();
	limit_check(loads() && told == 0 && player_told == 0, "a level with 255 bones and 16 parts in a model is loaded");
	limit_check(g_scenario == (s_loaded_scenario *)in_the_game(made_data.scenario), "its scenario is there");
	test_what_is_too_much();
	test_looks();
	test_links();
	test_blends();
	test_what_is_not_there();
	limit_check(loads() && told == 0 && player_told == 0, "the level without these is loaded as it is");
}
