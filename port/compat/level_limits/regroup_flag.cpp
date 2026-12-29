// Tests where cooperative players regroup when the next part of a level loads.
// The level marks the places with two flags, one for players on foot and one for vehicles.
// It can put a flag inside a wall. For players on foot, the game then tries the center of the lower collision
// sphere of the player who triggers the switch. For vehicles, it drops the destination.
// @with src/base/record_pool.cpp

#include "../../../src/players/player_creation.cpp"
#include "../../../src/base/data_iterator.cpp"
#include "record_pools.h"

enum { PLAYERS = 2, WALKERS = 0, VEHICLES = 1, NO_DESTINATION = -1000 };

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

static real const collision_radius = 0.25f;
static real center_height;
void __stdcall biped_get_collision_capsule(long, point3f *center, real *height, real *radius)
{
	center->x = center->y = 0.0f;
	center->z = center_height;
	*height = 0.5f;
	*radius = collision_radius;
}

void ai_dismount_other_bsp_riders(long, short) {}
void players_update_dead_flags(void) {}

static long first_player, moved;
static real walks_to, drives_to;
void __stdcall player_relocate_on_bsp_switch(long player_index, long, point3f const *position, point3f const *alternate)
{
	moved = player_index;
	walks_to = position->z;
	drives_to = alternate ? alternate->z : (real)NO_DESTINATION;
}

/* Records where the game asks the second player to regroup on foot and in a vehicle.
   If the flag for players on foot is inside solid ground, the game tries the center of the first player's
   lower collision sphere. If that point is also inside solid ground, the game asks for no move. */
static void gathers(real walkers, real vehicles, real first_player_height)
{
	flags[WALKERS].position.z = walkers;
	flags[VEHICLES].position.z = vehicles;
	center_height = first_player_height;
	globals.bsp_switch_trigger_index = 0;
	globals.bsp_switch_player_index = first_player;
	walks_to = drives_to = (real)NO_DESTINATION;
	players_relocate_after_bsp_load();
}

static void port_test(void)
{
	real const foot_flag_height = 1.0f, vehicle_flag_height = 2.0f, player_height = 5.0f;
	real const foot_destination = foot_flag_height + collision_radius;
	real const vehicle_destination = vehicle_flag_height + k_vehicle_regroup_lift;

	limit_seconds(3);
	g_player_records = new_pool("players", PLAYERS, sizeof(s_player_datum));
	first_player = record_pool_allocate(g_player_records);
	long second_player = record_pool_allocate(g_player_records);
	globals.player_count = PLAYERS;
	g_local_player_assignments = (s_local_player_assignments *)&globals;
	trigger.destination_flag_index = NONE;
	trigger.regroup_flag_index = WALKERS;
	trigger.alternate_flag_index = VEHICLES;
	scenario.bsp_switch_triggers = &trigger;
	scenario.cutscene_flags = flags;
	g_scenario = &scenario;

	gathers(foot_flag_height, vehicle_flag_height, player_height);
	limit_check(walks_to == foot_destination && drives_to == vehicle_destination, "a player goes to the flags");
	limit_check(moved == second_player && globals.bsp_switch_trigger_index == NONE,
		"it is the other one, and the move is over");
	gathers(-foot_flag_height, vehicle_flag_height, player_height);
	limit_check(walks_to == player_height && drives_to == vehicle_destination,
		"with the first flag in the ground one on foot goes to the first player");
	gathers(foot_flag_height, -vehicle_flag_height, player_height);
	limit_check(walks_to == foot_destination && drives_to == NO_DESTINATION, "with the second one in the ground no vehicle moves");
	gathers(-foot_flag_height, -vehicle_flag_height, -player_height);
	limit_check(walks_to == NO_DESTINATION && globals.bsp_switch_trigger_index == NONE,
		"with no free place nobody moves");
}
