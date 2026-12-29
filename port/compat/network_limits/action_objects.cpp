// Tests which object and player indexes the game accepts in a player's action when all machines play in step.
// The message gives all 32 bits of up to three object indexes. The game checks that each slot fits in its table.
// For the player aimed at, the message gives only the slot. The game reads the player's identifier from that slot.
// @with src/base/bitstream_reading_and_writing.cpp

#include "../../../src/network/simulation/simulation_update_encoding.cpp"
#include "limits.h"

enum { OBJECT_SLOTS = 2048, TEST_IDENTIFIER = 0x1234 };
s_record_pool *g_object_headers, *g_player_records;
void player_action_initialize(s_player_action *action)
{
	memset(action, 0, sizeof(*action));
	action->target_object_index = action->aimed_player_index = NONE;
}
bool player_action_input_has_valid_values(s_player_action const *) { return true; }

/* Writes an action and reads it back. Returns true if the game accepts it and the three object indexes
   and the player index all match the ones sent. */
static bool takes(long used, long struck, long aimed_at, long player = NONE)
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
	action.aimed_player_index = player;
	memset(packet, 0, sizeof(packet));
	stream_set_buffer(&stream, packet, sizeof(packet));
	stream.mode = _bitstream_mode_writing;
	player_action_encode(&stream, &action);
	bitstream_begin_reading(&stream);
	return player_action_decode(&stream, &read) && read.target.reference.index == used &&
		read.target.melee_target_index == struck && read.target_object_index == aimed_at && read.aimed_player_index == player;
}

static void port_test(void)
{
	static s_record_pool objects, players;
	static s_player_datum player_places[k_variant_player_limit];
	long const identifier_bits = TEST_IDENTIFIER << k_record_pool_salt_shift;
	long const last_object = identifier_bits | (OBJECT_SLOTS - 1);
	long const first_invalid_object = identifier_bits | OBJECT_SLOTS;
	long const last_player = identifier_bits | (k_variant_player_limit - 1);

	objects.maximum_count = OBJECT_SLOTS;
	g_object_headers = &objects;
	limit_check(takes(NONE, NONE, NONE), "an action without an object is taken");
	limit_check(takes(last_object, last_object, last_object), "one with objects that have a place is taken");
	limit_check(!takes(first_invalid_object, NONE, NONE), "an action with an object index past the last slot is refused");
	limit_check(!takes(NONE, first_invalid_object, NONE), "one that strikes such an object is refused");
	limit_check(!takes(NONE, NONE, first_invalid_object) && !takes(NONE, NONE, 0x7fffffff),
		"one that aims at such an object is refused");
	g_object_headers = NULL;
	limit_check(takes(NONE, NONE, NONE) && !takes(last_object, NONE, NONE),
		"before there is a table, one that names an object is refused");
	limit_check(!takes(NONE, NONE, NONE, last_player), "before there is a table of players, one that aims at a player is refused");
	players.size = sizeof(s_player_datum);
	players.data = (byte *)player_places;
	player_places[k_variant_player_limit - 1].identifier = TEST_IDENTIFIER;
	g_player_records = &players;
	limit_check(takes(NONE, NONE, NONE, last_player), "one that aims at the last player is taken");
}
