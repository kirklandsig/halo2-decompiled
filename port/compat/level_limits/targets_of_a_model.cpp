// Tests that a blast reaches more targets of a model than the 32 that the console has room for. The PC version has room for
// 256. A target is a marked place on the model that characters can aim at, and it can belong to a part that breaks.
// A blast beside an object splits its force among those that face it, such as the two halves of a door.
// A model of a level can have more than 32.

#include "../../../src/weapons/damage.cpp"
#include "record_pool_test.h"

enum { OBJECT };
enum { DEFINITION, EFFECT, MODEL, TAGS };
enum { CONSOLE_ROOM = 32, ROOM = 8 * CONSOLE_ROOM, TARGETS = 20000 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
s_current_game *g_current_game;
s_game_time_globals *g_game_time_globals;
c_game_engine_interface *g_game_engine_table[k_match_engine_table_size];
s_multiplayer_match_state *g_multiplayer_match_state;
static s_damage_info damage_info;
static s_model_target targets[TARGETS];
static s_object_region_state *part;
static long told;

void port_game_note(char const *) { told++; }
long __fastcall object_get_damage_info(long) { return (long)&damage_info; }
/* the blast is one unit away along the x axis */
real __fastcall vector3f_normalize_get_length(vector3f *) { return 1.0f; }

/* Every target lies at the origin of the level and faces along the x axis. */
short __fastcall object_find_markers(long, long, s_object_marker *markers, short, bool)
{
	memset(markers, 0, sizeof(*markers));
	markers->matrix.forward.i = 1.0f;
	return 1;
}

/* Sets off a blast in front of an object with count targets. Returns true if the damage level of its
   one damageable part rises. Only the target at index target belongs to that part. NONE leaves it without a target.
   When all targets share the blast, each gets half the part's vitality.
   Beyond the limit, the first 256 targets share the whole blast. */
static bool reaches(long count, long target)
{
	s_damage_effect_tag *effect = (s_damage_effect_tag *)g_tag_instances[EFFECT].bytes;
	s_damage_definition *blast = (s_damage_definition *)effect;
	s_damage_object_result accumulator;
	s_damage_event event;

	memset(&accumulator, 0, sizeof(accumulator));
	memset(&event, 0, sizeof(event));
	event.definition_index = EFFECT;
	event.owner.object_index = event.owner.player_index = NONE;
	event.owner.team = NONE;
	event.origin.x = event.scale = event.damage_multiplier = 1.0f;
	event.material_index.m_index = NONE;
	blast->minimum_radius = blast->maximum_radius = 10.0f;
	effect->definition.damage_lower = effect->definition.damage_upper = 0.5f * count;
	((s_model_tag_view *)g_tag_instances[MODEL].bytes)->target_count = count;
	for (long i = 0; i < count; i++)
	{
		targets[i].maximum_facing_angle = 1.0f;
		targets[i].damage_region_index = i == target ? 0 : NONE;
	}
	part->damage_level = 0;
	told = 0;
	damage_distribute_across_markers(&event, 0.0f, OBJECT, &accumulator);
	return part->damage_level > 0;
}

/* Makes an object with one part that can take damage. */
static void make_object(void)
{
	static s_object_header_datum header;
	static s_damage_info_region region;
	static s_tag_instance tags[TAGS];
	s_damage_object *object = (s_damage_object *)memory_before_a_wall(sizeof(s_unit_record) + sizeof(*part));

	g_object_headers = pool_of(&header);
	header.object = (s_object_common_datum *)object;
	object->type = _object_kind_scenery;
	object->first_child_object_index = object->replication_index = NONE;
	object->maximum_body_vitality = 1.0f;
	object->region_states_offset = sizeof(s_unit_record);
	object->region_states_size = sizeof(*part);
	part = (s_object_region_state *)((byte *)object + sizeof(s_unit_record));
	region.vitality = 1.0f;
	damage_info.regions = &region;
	damage_info.region_count = 1;
	tags[DEFINITION].bytes = memory_before_a_wall(sizeof(s_object_definition));
	((s_object_definition *)tags[DEFINITION].bytes)->model_tag_index = MODEL;
	tags[EFFECT].bytes = memory_before_a_wall(sizeof(s_damage_effect_tag));
	tags[MODEL].bytes = memory_before_a_wall(sizeof(s_model_tag_view));
	((s_model_tag_view *)tags[MODEL].bytes)->targets = targets;
	g_tag_instances = tags;
}

static void port_test(void)
{
	make_object();
	g_current_game = (s_current_game *)memory_before_a_wall(sizeof(s_current_game));
	g_game_time_globals = (s_game_time_globals *)memory_before_a_wall(sizeof(s_game_time_globals));
	g_multiplayer_match_state = (s_multiplayer_match_state *)memory_before_a_wall(sizeof(s_multiplayer_match_state));

	limit_check(reaches(1, 0) && reaches(CONSOLE_ROOM, CONSOLE_ROOM - 1), "a blast reaches each of 32 targets");
	limit_check(!reaches(CONSOLE_ROOM, NONE), "a target without a part takes its share to nowhere");
	limit_check(reaches(ROOM, CONSOLE_ROOM) && reaches(ROOM, ROOM - 1), "the 33rd and the 256th are reached too");
	limit_check(told == 0, "nothing is said");
	limit_check(reaches(ROOM + 1, ROOM - 1) && told == 1, "with one more the first 256 are reached, and the limit is told");
	limit_check(!reaches(TARGETS, TARGETS - 1) && told == 1, "so it is with many more");
}
