/* Scores multiplayer spawn points for one player and tests whether the player's biped fits.
   Nearby players, moving objects, map zones and the rules of the game all influence the choice.
   Each influence is a region that adds its weight to the score of the spawn points inside it. */

#ifndef PLAYER_SPAWN_INFLUENCES_H
#define PLAYER_SPAWN_INFLUENCES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_maximum_spawn_influences = 0x80 };

/* The types of influence. The globals tag has the radii and the weight of each type, and a level can change them. The
   weight decides whether a type draws players to a place or keeps them away. The game types add those for a ball,
   the hill and a territory. */
enum e_spawn_influence_type
{
	_spawn_enemy = 0,
	_spawn_teammate = 1,
	_spawn_vehicle_with_enemy = 2,
	_spawn_vehicle_without_enemy = 3,
	_spawn_vehicle_without_bipeds = 4,
	_spawn_ball_added_second = 5,  /* Oddball adds both at each ball, 6 before 5. */
	_spawn_ball_added_first = 6,
	_spawn_hill_added_second = 7,  /* King of the Hill adds both at the center of the hill, 8 before 7. */
	_spawn_hill_added_first = 8,
	_spawn_death_marker = 10,
	_spawn_friendly_territory = 11,
	k_spawn_influence_type_count = 12
};

/* One influence, with distances in world units. Within its height limits the weight depends on horizontal
   distance. It falls linearly from full weight at the inner radius to zero at the outer radius.
   If the inner radius is at least the outer radius, full weight applies everywhere inside the outer radius.
   hill_and_territories.cpp groups the five values after point in an array to match the original's code. */
struct s_spawn_influence
{
	point3f point;
	real inner_radius;
	real outer_radius;
	real upper_height;  /* Distance above point. */
	real lower_height;  /* Distance below point. */
	real weight;
};
CHECK_SIZE(s_spawn_influence, 0x20);

/* The spawn search builds one list and uses it for every candidate position. */
struct s_spawn_influence_list
{
	long count;
	s_spawn_influence influences[k_maximum_spawn_influences];
};
CHECK_SIZE(s_spawn_influence_list, 0x1004);

// A zone placed in the map adds its weight to nearby spawn points, at the start of a round or for respawns. Its filters
// decide for which teams and game types it does so. They rule out no spawn point.
struct s_spawn_zone
{
	dword unknown00;
	dword teams;  /* One bit per base of the map. The round assigns a team to each base (team_designators). */
	dword modes;  /* e_spawn_zone_mode_bit in player_spawn_influences.cpp. Zero admits every game type. */
	dword objective_conditions;  /* The k_spawn_condition_ bits in ctf_assault.cpp, from bit 0: flag away, flag home, bomb away, bomb home.
		Zero sets no condition. */
	point3f position;
	real lower_height;
	real upper_height;
	real inner_radius;
	real outer_radius;
	real weight;
};

/* A list of zones as it lies in the scenario. */
struct s_spawn_zone_list
{
	long count;
	s_spawn_zone *zones;
};
CHECK_SIZE(s_spawn_zone, 0x30);
CHECK_OFFSET(s_spawn_zone, lower_height, 0x1c);
CHECK_SIZE(s_spawn_zone_list, 0x8);

struct s_spawn_influence_override;

// How a level changes the spawn influences: its own height limits, radii and weights, and its zones.
// A zero lower or upper height inherits the default from the globals tag.
struct s_spawn_influence_settings
{
	real lower_height;
	real upper_height;
	real kill_plane_height;  /* item_is_below_kill_plane checks whether the item or its carrier's head
	                           is below this height. Zero disables the check. */
	byte unknown0c[0x48 - 0xc];
	long count;
	s_spawn_influence_override *types;
	s_spawn_zone_list respawn_zones;
	s_spawn_zone_list initial_zones;
};
CHECK_OFFSET(s_spawn_influence_settings, kill_plane_height, 0x8);
CHECK_OFFSET(s_spawn_influence_settings, respawn_zones, 0x50);
CHECK_OFFSET(s_spawn_influence_settings, initial_zones, 0x58);
CHECK_SIZE(s_spawn_influence_settings, 0x60);

/* The part of the scenario with the spawn settings. Only the first entry counts. */
struct s_scenario_spawn_settings_view
{
	byte unknown00[0x318];
	long count;
	s_spawn_influence_settings *settings;
};
CHECK_SIZE(s_scenario_spawn_settings_view, 0x320);

/* Loads radii, weights and height limits from the globals tag, then applies scenario overrides. */
void __fastcall spawn_influences_initialize();

/* Appends an influence at point with the radii and weight of the type, unless the list is full.
   Pass a type index from 0 through 11. e_spawn_influence_type names all but index 9. */
void __fastcall spawn_influence_add_by_type(long type, point3f const *point, s_spawn_influence_list *list);

/* Returns the score of a spawn point: the weights of the influences at the point plus a random share of the
   random weight in the globals tag. Outside multiplayer the score is zero.
   Deterministic scoring advances the caller's seed. Other draws advance g_random_seeds->local_seed.
   The player index is unused. */
real __fastcall spawn_point_score(
	point3f const *point, long player_index, bool deterministic, s_spawn_influence_list *list,
	dword *seed);

/* Collects what influences the player's spawn. Clears the list, then adds map zones, moving objects, players
   and game type influences in that order.
   Once the list is full, later influences are dropped. Outside multiplayer the list stays empty. */
void __fastcall spawn_influences_collect(long player_index, s_spawn_influence_list *list);

/* Tells whether a biped with this tag has room at position. Tests the tag's first pill or, if absent, its first
   sphere 0.0701 units above position. Returns true for NONE or if no contact blocks the spawn. */
bool __fastcall spawn_point_has_room(long tag_index, point3f const *position);

#endif
