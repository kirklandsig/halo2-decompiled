// A player's action in a game that all machines play in step. It names up to three objects by all their 32 bits, and the game
// looks each up in its table of objects.
// @with src/bitstream_reading_and_writing.cpp

#include "../../../src/simulation_update_encoding.cpp"
#include "limits.h"

enum { PLACES = 2048 };
s_record_pool *g_object_headers, *g_player_records;
void player_action_initialize(s_player_action *action) { memset(action, 0, sizeof(*action)); action->target_object_index = NONE; }
bool player_action_input_has_valid_values(s_player_action const *) { return true; }

/* Writes an action with these objects, reads it back, and tells whether the game takes it. */
static bool takes(long used, long struck, long aimed_at)
{
	static byte packet[256];
	s_player_action action, read;
	s_bitstream stream;

	player_action_initialize(&action);
	action.target.reference.kind = used == NONE ? 0 : _interaction_weapon;
	action.target.reference.index = used;
	action.target.melee_target_index = struck;
	action.targeting_weights.primary_score = aimed_at == NONE ? 0.0f : 1.0f;
	action.target_object_index = aimed_at;
	action.target_marker_index = NONE;
	action.aimed_player_index = NONE;
	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	player_action_encode(&stream, &action);
	bitstream_begin_reading(&stream);
	return player_action_decode(&stream, &read) && read.target.reference.index == used &&
		read.target.melee_target_index == struck && read.target_object_index == aimed_at;
}

static void port_test(void)
{
	static s_record_pool objects;
	long const last = 0x12340000 | (PLACES - 1), behind = 0x12340000 | PLACES;

	objects.maximum_count = PLACES;
	g_object_headers = &objects;
	limit_check(takes(NONE, NONE, NONE), "an action without an object is taken");
	limit_check(takes(last, last, last), "one with objects that have a place is taken");
	limit_check(!takes(behind, NONE, NONE), "one that uses an object behind the last place is refused");
	limit_check(!takes(NONE, behind, NONE), "one that strikes such an object is refused");
	limit_check(!takes(NONE, NONE, behind) && !takes(NONE, NONE, 0x7fffffff), "one that aims at such an object is refused");
	g_object_headers = NULL;
	limit_check(takes(NONE, NONE, NONE) && !takes(last, NONE, NONE), "before there is a table, one that names an object is refused");
}
