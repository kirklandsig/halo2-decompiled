// Test a grenade throw near more than 32 friendly actors and up to four players.
// The game keeps up to 32 friendly actors and adds the players after them. It tests the grenade's
// path against a capsule around each person, an upright cylinder with rounded ends.
// Check that the number of player capsule tests matches the number of players and that the stack guard stays intact.
// @with src/ai/ai.cpp
// @flags -fstack-protector-all
//
// ai_projectile_path_is_clear keeps the capsules in an array on the stack. On the console the players can run past
// its end. The port's array has room for them. The compiler puts a guard word after the array and asks
// __security_check_cookie to check it on return.

#include "../../../src/ai/ai_projectile_clearance.cpp"
#include "actor_datum.h"
#include "bit_vector.h"
#include "game_allegiances.h"
#include "game_loop.h"
#include "globals.h"
#include "object_kinds.h"
#include "player_datum.h"
#include "slot_handler.h"
#include "unit_record.h"
#include "check.h"
#include <string.h>

enum
{
	k_friend_limit = 32, k_friends = 40, k_most_players = 4,
	k_units = k_friends + k_most_players,
	/* The salt identifies this use of a slot in the actor pool. */
	k_actor_salt_bits = 1 << k_record_pool_salt_shift
};

static s_record_pool actors, clumps, players, objects;
s_record_pool *g_actors = &actors, *g_clumps = &clumps, *g_player_records = &players, *g_object_headers = &objects;
static s_actor_view friends[k_friends + 1];       // the last one throws
static s_clump group;
static s_player_datum player_records[k_most_players];
static dword player_bits;
static s_object_header_datum headers[k_units];
static s_unit_record units[k_units];
static s_game_allegiance_globals all_at_peace;
s_game_allegiance_globals *g_game_allegiance_globals = &all_at_peace;
static s_current_game campaign;
s_current_game *g_current_game = &campaign;

static int capsule_tests, player_capsule_tests;

extern "C" void __cdecl exit(int);
extern "C" unsigned long __security_cookie = 0x9d2c5681;
extern "C" __attribute__((fastcall)) void __security_check_cookie_word(unsigned long word)
	__asm__("__security_check_cookie");
extern "C" __attribute__((fastcall, no_stack_protector)) void __security_check_cookie_word(unsigned long word)
{
	if (word != __security_cookie)
	{
		port_check(false, "nothing is written past the end of the table");
		exit(1);
	}
}

/* Store the unit index in the capsule's x coordinate so the distance test can count players separately. */
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius)
{
	center->x = (real)(object_index & k_object_pool_index_mask);
	center->y = center->z = 0.0f;
	*height = 0.0f;
	*radius = 0.25f;
}
bool bit_vector_has_bit(dword const *bits, long index) { return bit_vector_test(bits, index); }
long actor_resolve_object_prop(long, long, bool) { return NONE; }
bool __stdcall collision_trace_line(long, point3f const *, vector3f const *, long, long, s_collision_test_result *)
{
	return false;
}
long segments_are_within_radius(point3f const *, vector3f const *, point3f const *friend_center, vector3f const *, real)
{
	capsule_tests++;
	player_capsule_tests += friend_center->x >= (real)k_friends;
	return 0;
}

/* Activate the first player_count players and check one flight step against all the collected capsules. */
static void throw_beside(long player_count)
{
	static point3f origin;
	static vector3f velocity = { 1.0f, 0.0f, 1.0f };

	players.high_water_index = players.actual_count = player_count;
	player_bits = (1 << player_count) - 1;
	capsule_tests = player_capsule_tests = 0;
	bool is_clear = ai_projectile_path_is_clear(k_actor_salt_bits | k_friends, &origin, &velocity,
		k_projectile_step_seconds, -1.0f, NONE, false);
	port_check(is_clear, "nobody is in the grenade's way");
	/* The two counts tell us how many capsules were tested, without identifying players or recording their order. */
	port_check(capsule_tests == k_friend_limit + player_count && player_capsule_tests == player_count,
		"32 friend capsule tests and as many player capsule tests as players");
}

static void port_test(void)
{
	campaign.game_mode = _game_mode_campaign_level;
	memset(&all_at_peace, 0xff, sizeof(all_at_peace));
	actors.data = (byte *)friends;
	clumps.data = (byte *)&group;
	objects.data = (byte *)headers;
	players.data = (byte *)player_records;
	players.size = sizeof(s_player_datum);
	players.maximum_count = k_most_players;
	players.bitmap = &player_bits;

	/* Link all 40 friends into the thrower's clump. The thrower occupies the last actor slot. */
	group.first_actor_index = k_actor_salt_bits;
	for (long i = 0; i <= k_friends; i++)
	{
		friends[i].next_clump_actor_index = i < k_friends ? k_actor_salt_bits | (i + 1) : NONE;
		friends[i].unit_index = i < k_friends ? i : NONE;
		friends[i].vehicle_index = friends[i].first_prop_ref_index = NONE;
	}

	/* The friends occupy the first unit slots and the players follow them. */
	for (long i = 0; i < k_units; i++)
	{
		headers[i].type = _object_kind_biped;
		headers[i].object = (s_object_common_datum *)&units[i];
		headers[i].object->parent_index = NONE;
	}
	for (long i = 0; i < k_most_players; i++)
		player_records[i].unit_index = k_friends + i;

	for (long player_count = 1; player_count <= k_most_players; player_count++)
		throw_beside(player_count);
}
