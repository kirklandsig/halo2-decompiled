// Tests an object whose model is drawn with more bones than the model says. The object's memory has a place for each bone.
// The console makes as many places as the model says, with a minimum of one.
// The PC version makes more if more bones are drawn.

#include "../../../src/objects/object_creation.cpp"
#include "../../../include/rendering/render_model_tag.h"
#include "record_pool_test.h"

enum { DEFINITION, MODEL, DRAWN, TAGS };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
s_game_time_globals *g_game_time_globals;
short g_scenario_loaded_structure;
s_object_globals *g_object_globals;
static s_object_type_definition crate;
s_object_type_definition *g_object_type_definition_table[k_object_type_count];
static long places;	/* the bones that the object gets memory for */

long __stdcall object_allocate(short) { return 0; }
void __stdcall object_free(long) {}
void __fastcall object_hide_or_show(long, bool) {}
bool __fastcall object_get_lightmap_models(long, long *, long *) { return false; }
void __fastcall physlib_memory_relieve_pressure(void) {}

/* Records how many bone matrices the object asks for. Returns true for other requests so creation
   can continue. Returns false at the request for bone matrices to stop creation there. */
bool __fastcall object_memory_append(long, long block_offset, short size, long)
{
	if (block_offset != (long)offsetof(s_object_common_datum, node_matrices_size))
		return true;
	places = size / (long)sizeof(transform4x3f);
	return false;
}

/* Returns the places for bones in an object whose model says one number of them and is drawn with another. */
static long places_for(long bones, long drawn)
{
	s_object_placement_data placement;

	memset(&placement, 0, sizeof(placement));
	placement.tag_index = DEFINITION;
	placement.flags = k_placement_skip_adjustment_flag;
	((s_model_tag_view *)g_tag_instances[MODEL].bytes)->node_count = bones;
	((s_render_model_tag_view *)g_tag_instances[DRAWN].bytes)->node_count = drawn;
	places = NONE;
	object_new_from_placement(&placement);
	return places;
}

static void port_test(void)
{
	static s_tag_instance tags[TAGS];
	static s_object_header_datum header;
	static s_object_globals globals;
	s_object_definition *definition = (s_object_definition *)memory_before_a_wall(sizeof(s_object_definition));
	s_model_tag_view *model = (s_model_tag_view *)memory_before_a_wall(sizeof(s_model_tag_view));

	header.object = (s_object_common_datum *)memory_before_a_wall(sizeof(s_object_common_datum));
	g_object_headers = pool_of(&header);
	g_object_globals = &globals;
	g_game_time_globals = (s_game_time_globals *)memory_before_a_wall(sizeof(s_game_time_globals));
	for (long i = 0; i < k_object_type_count; i++)
		g_object_type_definition_table[i] = &crate;
	definition->object_type = _object_kind_crate;
	definition->model_tag_index = MODEL;
	model->render_model_index = DRAWN;
	model->animation_graph_index = model->collision_model_index = NONE;
	tags[DEFINITION].bytes = (byte *)definition;
	tags[MODEL].bytes = (byte *)model;
	tags[DRAWN].bytes = memory_before_a_wall(sizeof(s_render_model_tag_view));
	g_tag_instances = tags;

	limit_check(places_for(20, 20) == 20 && places_for(20, 5) == 20, "an object has a place for each bone of its model");
	limit_check(places_for(20, 21) == 21 && places_for(1, 255) == 255, "and for each one that is drawn");
	limit_check(places_for(0, 0) == 1, "it has at least one");
	model->render_model_index = NONE;
	limit_check(places_for(20, 21) == 20, "without anything to draw it has those of its model");
}
