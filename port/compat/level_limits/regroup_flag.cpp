// The flag of a level where the players of a cooperative game gather when the next part of the level is loaded. In a
// level that somebody made the flag can stand inside a wall.
// @with src/record_pool.cpp

#include "../../../src/player_creation.cpp"
#include "../../../src/data_iterator.cpp"
#include "../network_limits/limits.h"

enum { PLAYERS = 2, WALKERS = 0, VEHICLES = 1, NOBODY_MOVES = -1000 };

s_record_pool *g_player_records;
s_local_player_assignments *g_local_player_assignments;
s_loaded_scenario *g_scenario;
s_object_search_marks g_object_search_marks;
short g_scenario_loaded_structure;

static s_players_globals globals;
static s_loaded_scenario scenario;
static s_cutscene_flag flags[2];
static s_bsp_switch_trigger trigger;

/* The ground is solid below height 0. */
bool __stdcall collision_point_is_inside_solid(long, s_vehicle_ray const *point, long, long)
{
	return ((point3f const *)point)->z < 0.0f;
}

static real center_height;
void __stdcall biped_get_collision_capsule(long, point3f *center, real *height, real *radius)
{
	center->x = center->y = 0.0f;
	center->z = center_height;
	*height = 0.5f;
	*radius = 0.25f;
}

void ai_dismount_other_bsp_riders(long, short) {}
void players_update_dead_flags(void) {}

static long first_player, moved;
static real walks_to, drives_to;
void __stdcall player_relocate_on_bsp_switch(long player_index, long, point3f const *position, point3f const *alternate)
{
	moved = player_index;
	walks_to = position->z;
	drives_to = alternate ? alternate->z : (real)NOBODY_MOVES;
}

/* Records where the game asks the second player to regroup on foot and in a vehicle.
   If the flag for players on foot is inside solid ground, the game tries the first player's position.
   If that position is also inside solid ground, the game asks for no move. */
static void gathers(real walkers, real vehicles, real other_player)
{
	flags[WALKERS].position.z = walkers;
	flags[VEHICLES].position.z = vehicles;
	center_height = other_player;
	globals.bsp_switch_trigger_index = 0;
	globals.bsp_switch_player_index = first_player;
	walks_to = drives_to = (real)NOBODY_MOVES;
	players_relocate_after_bsp_load();
}

static void port_test(void)
{
	limit_seconds(3);
	g_player_records = (s_record_pool *)memory_before_a_wall(
		sizeof(s_record_pool) + sizeof(dword) + PLAYERS * sizeof(s_player_datum));
	record_pool_initialize_in_place(g_player_records, "players", PLAYERS, sizeof(s_player_datum), 0, NULL);
	record_pool_activate(g_player_records);
	first_player = record_pool_allocate(g_player_records);
	long second_player = record_pool_allocate(g_player_records);
	globals.player_count = PLAYERS;
	g_local_player_assignments = (s_local_player_assignments *)&globals;
	trigger.destination_flag_index = NONE;
	trigger.regroup_flag_index = WALKERS;
	trigger.alternate_flag_index = VEHICLES;
	scenario.relocations = (byte *)&trigger;
	scenario.cutscene_flags = flags;
	g_scenario = &scenario;

	gathers(1.0f, 2.0f, 5.0f);
	limit_check(walks_to == 1.25f && drives_to == 3.0f, "a player goes to the flags");
	limit_check(moved == second_player && globals.bsp_switch_trigger_index == NONE,
		"it is the other one, and the move is over");
	gathers(-1.0f, 2.0f, 5.0f);
	limit_check(walks_to == 5.0f && drives_to == 3.0f,
		"with the first flag in the ground one on foot goes to the first player");
	gathers(1.0f, -2.0f, 5.0f);
	limit_check(walks_to == 1.25f && drives_to == NOBODY_MOVES, "with the second one in the ground no vehicle moves");
	gathers(-1.0f, -2.0f, -5.0f);
	limit_check(walks_to == NOBODY_MOVES && globals.bsp_switch_trigger_index == NONE,
		"with no free place nobody moves");
}
