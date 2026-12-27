// The friends that a character must not hit when it fires. A level can put more than 32 of them together, and the
// players come on top.
// @with src/quaternion_and_segment_math.cpp src/record_pool.cpp

#include "../../../src/ai.cpp"
#include "../network_limits/limits.h"

enum { FRIENDS = k_maximum_friendly_fire_capsules, PLAYERS = 4, ACTORS = 1 + FRIENDS, UNITS = FRIENDS + PLAYERS };

s_record_pool *g_actors, *g_clumps, *g_object_headers, *g_player_records;
s_current_game *g_current_game;
s_game_allegiance_globals *g_game_allegiance_globals;

static s_actor_view actors[ACTORS];
static s_clump clump;
static s_object_header_datum headers[UNITS];
static s_object_common_datum bodies[UNITS];
static s_player_datum *players[PLAYERS];
static s_current_game game;

/* Body N stands N yards to the east. */
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius)
{
	center->x = (real)object_index;
	center->y = center->z = 0.0f;
	*height = 0.0f;
	*radius = 0.1f;
}

long __fastcall actor_resolve_object_prop(long object_index, long, bool) { return 1000 + object_index; }

/* Returns the object number of the friend who blocks a shot to the north, or NONE if the shot is clear.
   The game gives a reference for a player but gives NONE for a member of the shooter's group.
   Each body stands at its own number on the east axis, so the shot's east coordinate identifies that member. */
static long hit_by_shot_at(real east, long friends, long excluded)
{
	point3f origin = { east, -5.0f, 0.0f };
	vector3f direction = { 0.0f, 10.0f, 0.0f };
	long blocker = NONE - 1;

	actors[friends].next_index = NONE;
	bool clear = ai_firing_line_is_clear(0, excluded, &origin, &direction, &blocker);
	if (friends < FRIENDS)
		actors[friends].next_index = friends + 1;
	return clear ? NONE : blocker == NONE ? (long)east : blocker - 1000;
}

static s_record_pool *pool_of(void *records)
{
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(sizeof(s_record_pool));
	pool->data = (byte *)records;
	return pool;
}

static void port_test(void)
{
	g_player_records = (s_record_pool *)memory_before_a_wall(
		sizeof(s_record_pool) + sizeof(dword) + PLAYERS * sizeof(s_player_datum));
	record_pool_initialize_in_place(g_player_records, "players", PLAYERS, sizeof(s_player_datum), 0, NULL);
	record_pool_activate(g_player_records);
	g_actors = pool_of(actors);
	g_clumps = pool_of(&clump);
	g_object_headers = pool_of(headers);
	g_current_game = &game;             /* where only one's own team is a friend */
	for (long i = 0; i < UNITS; i++)
	{
		headers[i].type = _object_kind_biped;
		headers[i].object = &bodies[i];
		bodies[i].parent_index = NONE;
	}
	for (long i = 0; i < ACTORS; i++)
	{
		actors[i].unit_index = i - 1;
		actors[i].vehicle_index = NONE;
		actors[i].next_index = i < FRIENDS ? i + 1 : NONE;
		actors[i].first_prop_ref_index = NONE;
		actors[i].team = k_ai_player_team;
	}
	clump.first_actor_index = 0;
	for (long i = 0; i < PLAYERS; i++)
	{
		players[i] = (s_player_datum *)(g_player_records->data +
			(record_pool_allocate(g_player_records) & 0xffff) * sizeof(s_player_datum));
		players[i]->unit_index = i < 2 ? FRIENDS + i : NONE;
	}

	limit_check(hit_by_shot_at(2.0f, 3, NONE) == 2 && hit_by_shot_at(3.0f, 3, NONE) == NONE,
		"a friend is seen, and a free line is free");
	limit_check(hit_by_shot_at((real)FRIENDS, 3, NONE) == FRIENDS, "a player is seen too");
	limit_check(hit_by_shot_at((real)FRIENDS, 3, FRIENDS) == NONE, "one that may be hit is not");
	for (long i = 2; i < PLAYERS; i++)
		players[i]->unit_index = FRIENDS + i;
	limit_check(hit_by_shot_at((real)(UNITS - 1), FRIENDS, NONE) == UNITS - 1,
		"the last of four players behind 32 friends is seen");
	limit_check(hit_by_shot_at(-1.0f, FRIENDS, NONE) == NONE, "and a line past all of them is free");
}
