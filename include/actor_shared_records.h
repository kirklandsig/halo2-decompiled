/* ACTOR_SHARED_RECORDS.H: game functions outside 0x1c0000..0x1cffff that lane C's
   sources call and nobody has decompiled yet. src/stubs/lane_c.cpp defines
   them (the ones lane B calls too are in slot_handler.h); whoever decompiles one moves its prototype to the callee's own header
   and deletes the stub. Functions retail calls with stack arguments only
   (ret N, nothing in registers) are declared __stdcall so the call sites
   match; the rest take LTCG register conventions retail chose from their
   bodies, which a stub can't reproduce. */

#ifndef ACTOR_SHARED_RECORDS_H
#define ACTOR_SHARED_RECORDS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "object_markers.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"
#include "path.h"
#include "actor_path_settings.h"

/* the actor's tag entry actor_get_character_melee_settings returns (0x40 bytes) */
struct s_character_melee_settings
{
	long unknown00;
	real initiation_range;
	real attack_probability;
	real strike_range;
	real pursuit_range;
	long maximum_approach_time;
	real cooldown_time;
	byte unknown1c[0x40 - 0x1c];
};

/* a collision result (0x5c bytes, all of which collision_trace_line writes) */
struct s_collision_test_result
{
	byte type_and_fraction[8];
	point3f point;
	byte unknown14[0x24 - 0x14];
	short surface_type_index;
	byte unknown26[0x5c - 0x26];
};

/* the scenario's firing positions: g_scenario holds a block (+0x1d8) whose
   first element holds the zones; a position reference is the zone index in
   the high word and the position index in the low word */
struct s_firing_position
{
	byte unknown00[0x20];
	s_actor_point_target target;
	long sector_index;
	real facing;
	byte unknown38[4];
};

struct s_firing_zone
{
	byte unknown00[0x20];
	long position_count;
	s_firing_position *positions;
	short bsp_index;
	byte unknown2a[2];
	byte flags;
	byte unknown2d[3];
};

struct s_firing_zone_set
{
	long zone_count;
	s_firing_zone *zones;
};

struct s_scenario_firing_view
{
	byte unknown000[0x1d8];
	long zone_set_count;
	s_firing_zone_set *zone_sets;
};

inline s_firing_position *firing_position_get(long reference)
{
	s_scenario_firing_view *scenario = (s_scenario_firing_view *)g_scenario;

	return &scenario->zone_sets->zones[(reference >> 16) & 0xffff].positions[reference & 0xffff];
}

/* the prop search (0x758 bytes) of firing_position_search_with_fallback and actor_find_firing_position */
struct s_prop_search_point
{
	real weight;
	point3f position;
};

struct s_prop_search
{
	short type;
	byte unknown02[0x14 - 0x2];
	bool allows_fallback_candidates;
	byte unknown15[0x19 - 0x15];
	bool unknown19;
	byte unknown1a[0x59 - 0x1a];
	bool allows_both_area_types;
	byte unknown5a[0x70 - 0x5a];
	long point_count;
	s_prop_search_point points[32];
	byte unknown274[0x758 - 0x274];
};

real random_draw_fraction(dword *seed);
void *actor_get_character_melee_settings(long actor_index);
long game_time_seconds_to_ticks(real seconds);
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
bool __stdcall actor_plan_path(long actor_index, long unknown);
void actor_initialize_path_source(long actor_index, s_path_source *source);
bool path_search_run(byte *buffer);
bool path_estimate_distance(byte *buffer, long unknown, s_actor_point_target const *target, real *distance, long a, long b);
s_reference firing_position_search_with_fallback(s_prop_search *search, long actor_index, s_firing_position_candidate_view *entry, long *b, byte *buffer, bool *c);
void actor_refresh_target_scores(long actor_index);

long path_probe_ground_along_axis(vector3f const *up, point3f const *point, long *unknown, s_collision_test_result *collision);
short path_find_search_node(s_path_search_state *state, long node_index);

#endif
