// Tests how many objects a hit reaches in a chain of attached objects. The damage goes from the outermost object to the
// one that was hit. The game has places for 16 of them, and the scripts of a level can attach more in a row. The hit
// then does not reach the outer ones. A blast skips the chain and hits each object by itself.

#include "../../../src/weapons/damage.cpp"
#include "record_pool_test.h"

enum { PLACES = k_maximum_damage_objects_in_chain, OBJECTS = 60, HIT = 0, DEFINITION = 0, EFFECT = 1 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
s_current_game *g_current_game;
c_game_engine_interface *g_game_engine_table[k_match_engine_table_size];
s_multiplayer_match_state *g_multiplayer_match_state;
static s_object_header_datum headers[OBJECTS];
static long visited[2 * OBJECTS], visit_count, notes;

void port_game_note(char const *) { notes++; }
void __fastcall simulation_event_send_damage_aftermath(long, s_damage_report const *) {}
/* Record each object the game asks about and return zero. The first lookup is for the object that takes
   the hit. The remaining lookups give the order in which the damage reaches the objects. */
long __fastcall object_get_damage_info(long object_index)
{
	visited[visit_count++] = object_index;
	return 0;
}

/* Hits the innermost object and returns the number of objects the damage reaches. Skip the initial lookup
   of the object that takes the hit. Return NONE if the visits do not run from the outermost object reached
   back to the one that takes the hit. */
static long reached_of(long count, dword flags)
{
	s_damage_event event;

	memset(&event, 0, sizeof(event));
	event.definition_index = EFFECT;
	event.flags = flags;
	event.owner.object_index = event.owner.player_index = NONE;
	event.owner.team = NONE;
	event.shot_identifier = NONE;
	for (long i = 0; i < count; i++)
		DAMAGE_OBJECT(i)->parent_object_index = i + 1 < count ? i + 1 : NONE;
	visit_count = notes = 0;
	damage_apply_to_object(&event, HIT, NONE, NONE, NONE, NULL);
	for (long i = 1; i < visit_count; i++)
	{
		if (visited[i] != visit_count - 1 - i)
			return NONE;
	}
	return visit_count - 1;
}

static void port_test(void)
{
	static s_tag_instance tags[2];

	g_object_headers = pool_of(headers);
	for (long i = 0; i < OBJECTS; i++)
	{
		headers[i].object = (s_object_common_datum *)memory_before_a_wall(sizeof(s_unit_record));
		DAMAGE_OBJECT(i)->type = _object_kind_scenery;
		DAMAGE_OBJECT(i)->physlib_component_index = NONE;
		DAMAGE_OBJECT(i)->first_child_object_index = NONE;
	}
	tags[DEFINITION].bytes = memory_before_a_wall(sizeof(s_object_definition));
	((s_object_definition *)tags[DEFINITION].bytes)->model_tag_index = NONE;
	tags[EFFECT].bytes = memory_before_a_wall(sizeof(s_damage_effect_tag));
	g_tag_instances = tags;
	g_current_game = (s_current_game *)memory_before_a_wall(sizeof(s_current_game));
	g_multiplayer_match_state = (s_multiplayer_match_state *)memory_before_a_wall(sizeof(s_multiplayer_match_state));

	limit_check(reached_of(1, 0) == 1 && reached_of(3, 0) == 3 && notes == 0, "a hit goes through all objects of a chain");
	limit_check(reached_of(PLACES, 0) == PLACES && notes == 0, "16 of them");
	limit_check(reached_of(PLACES + 1, 0) == PLACES && notes == 1, "the 17th is left out, and the game says so");
	limit_check(reached_of(OBJECTS, 0) == PLACES && notes == 1, "of 60 the inner 16 are hit");
	limit_check(reached_of(OBJECTS, k_damage_blast) == 1 && notes == 0, "a blast hits each object by itself");
}
