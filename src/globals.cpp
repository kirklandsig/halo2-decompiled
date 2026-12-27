/* The definitions of the global state that many source files share (globals.h), and of constants that
   several of them use: colors, unit vectors and transforms, angles, and the paths of maps. */
#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "game_results_object.h"
#include "checkpoint_sequence.h"

#include "bipeds.h"
#include "vehicles.h"
#include "weapons.h"
#include "equipment.h"
#include "garbage.h"
#include "projectiles.h"
#include "scenery.h"
#include "machine_object_type.h"
#include "device_control.h"
#include "scenario_light_fixtures.h"
#include "crates.h"
#include "sound_emitter.h"
#include "creature_object_type.h"
#include "virtual_memory.h"

enum
{
	k_real_math_zero_component_count = 6,
	k_actor_behavior_allowed_type_word_count = 5
};

/* The file name of the network configuration, and the paths of maps that the game keeps on the utility
   drive. */
extern wchar_t const g_network_configuration_filename[] = L"network_configuration.dat";
extern char const g_map_introduction_path_literal[] = "scenarios\\solo\\00a_introduction\\00a_introduction";
extern char const g_map_campaign_shared_path_literal[] = "scenarios\\shared\\shared\\single_player_shared";
extern char const g_map_shared_path_literal[] = "scenarios\\shared\\shared\\shared";

/* Shared real constants: scales, distances in world units and angles in radians. Other files read
   them directly or copy them into globals of their own when the game starts. */
extern real const g_real_math_two_pi = 6.2831855f;
extern real const g_camera_secondary_axis_scale = 0.075f;
extern real const g_real_math_lowest_float = -3.402823466e+38f;
extern real const g_real_math_highest_float = 3.402823466e+38f;
extern real const g_visibility_byte_fraction_scale = 0.003921569f;
extern real const g_placement_default_leaf_radius = 4.0f;
extern real const g_math_degrees_to_radians = 0.017453292f;
extern real const g_placement_default_search_radius = 40.0f;
extern real const g_particle_immediate_impact_fraction = 0.16666667f;
extern real const g_ai_inner_radial_angle = 0.5235988f;
extern real const g_player_look_pitch_threshold = 0.2617994f;
extern real const g_math_real_pi = 3.1415927f;
extern real const g_unit_animation_weight_scale = 0.0078125f;
extern real const g_havok_mass_ratio_floor = 0.0625f;
extern real const g_camera_first_person_fov_limit = 1.9198621f;
extern real const g_view_fallback_horizontal_fov = 1.2217305f;
extern real const g_sound_milliseconds_per_unit = 8.964706f;
extern real const g_character_flight_rest_threshold = 0.034906585f;
extern real const g_ai_forward_cone_half_angle = 0.05235988f;
extern real const g_ai_outer_radial_angle = 0.9599311f;

s_game_time_globals *g_game_time_globals;
s_record_pool *g_object_headers;
s_current_game *g_current_game;
s_hud_globals_definition *g_hud_tag_settings;
s_tag_instance *g_tag_instances;

// Colors use alpha, red, green and blue in that order.
color4f const g_color_opaque_white = { 1.0f, 1.0f, 1.0f, 1.0f };
color4f const g_color_opaque_gray = { 1.0f, 0.5f, 0.5f, 0.5f };
color4f const g_color_opaque_black = { 1.0f, 0.0f, 0.0f, 0.0f };
color4f const g_color_opaque_red = { 1.0f, 1.0f, 0.0f, 0.0f };
color4f const g_color_opaque_green = { 1.0f, 0.0f, 1.0f, 0.0f };
color4f const g_color_opaque_blue = { 1.0f, 0.0f, 0.0f, 1.0f };
color4f const g_color_opaque_yellow = { 1.0f, 1.0f, 1.0f, 0.0f };
color4f const g_color_opaque_pink = { 1.0f, 1.0f, 0.41f, 0.7f };
color4f const g_color_opaque_orange = { 1.0f, 1.0f, 0.5f, 0.0f };

real const g_real_math_zero_components[k_real_math_zero_component_count] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
transform4x3f const g_matrix4x3_identity_transform =
{
	1.0f,
	{ { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } } },
	{ 0.0f, 0.0f, 0.0f }
};
transform4x3f const g_matrix4x3_negative_identity =
{
	1.0f,
	{ { { -1.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } } },
	{ 0.0f, 0.0f, 0.0f }
};

point3f *g_real_math_origin3d = (point3f *)g_real_math_zero_components;
s_tag_header_globals *g_globals_tag;
vector3f *g_real_math_zero_vector3d = (vector3f *)g_real_math_zero_components;

long g_animation_rotation_channel_index;
long g_animation_translation_channel_index;
long g_animation_scale_channel_index;
s_animation_output *g_animation_decode_output;

/* The definition of each object type. The position in the table is the number of the type. */
s_object_type_definition *g_object_type_definition_table[k_object_type_count] =
{
	(s_object_type_definition *)&g_object_type_biped,
	(s_object_type_definition *)&g_object_type_vehicle,
	(s_object_type_definition *)&g_object_type_weapon,
	(s_object_type_definition *)&g_object_type_equipment,
	(s_object_type_definition *)&g_object_type_garbage,
	(s_object_type_definition *)&g_object_type_projectile,
	(s_object_type_definition *)&g_object_type_scenery,
	(s_object_type_definition *)&g_object_type_machine,
	(s_object_type_definition *)&g_object_type_control,
	(s_object_type_definition *)&g_object_type_light_fixture,
	(s_object_type_definition *)&g_object_type_sound_scenery,
	(s_object_type_definition *)&g_object_type_crate,
	(s_object_type_definition *)&g_object_type_creature
};

vector3f *g_real_math_forward3d = (vector3f *)&g_matrix4x3_identity_transform.forward;
vector3f *g_real_math_left3d = (vector3f *)&g_matrix4x3_identity_transform.left;
vector3f *g_real_math_up3d = (vector3f *)&g_matrix4x3_identity_transform.up;

c_data_allocator *g_memory_noop_allocator = (c_data_allocator *)&g_null_memory_allocator;
s_record_pool *g_online_tasks;
s_record_pool *g_player_records;
s_multiplayer_match_state *g_multiplayer_match_state;

/* The multiplayer game engines by engine index, copied from their pointers when the game starts. Capture
   the flag (1) and assault (9) share an engine, and the indices 0, 5, 6 and 10 have none. */
class c_game_engine;
extern c_game_engine *g_game_engine_ctf_assault;
extern c_game_engine *g_kill_scoring_mode_engine;
extern c_game_engine *g_ball_possession_mode_engine;
extern c_game_engine *g_game_engine_hill;
extern c_game_engine *g_juggernaut_game_engine;
extern c_game_engine *g_territories_mode_engine;
c_game_engine_interface *g_game_engine_table[k_match_engine_table_size];

struct c_engine_table_initializer
{
	c_engine_table_initializer()
	{
		g_game_engine_table[_match_engine_capture_the_flag] = (c_game_engine_interface *)g_game_engine_ctf_assault;
		g_game_engine_table[_match_engine_slayer] = (c_game_engine_interface *)g_kill_scoring_mode_engine;
		g_game_engine_table[_match_engine_oddball] = (c_game_engine_interface *)g_ball_possession_mode_engine;
		g_game_engine_table[_match_engine_king_of_the_hill] = (c_game_engine_interface *)g_game_engine_hill;
		g_game_engine_table[_match_engine_juggernaut] = (c_game_engine_interface *)g_juggernaut_game_engine;
		g_game_engine_table[_match_engine_territories] = (c_game_engine_interface *)g_territories_mode_engine;
		g_game_engine_table[_match_engine_assault] = (c_game_engine_interface *)g_game_engine_ctf_assault;
		g_game_engine_table[_match_engine_invalid] = NULL;
	}
};
static c_engine_table_initializer initialize_engine_table;

s_local_player_assignments *g_local_player_assignments;
s_network_heap_globals g_network_heap;
real g_math_real_zero;
s_record_pool *g_actors;
s_record_pool *g_clumps;
s_loaded_scenario *g_scenario;
s_structure_bsp_tag *g_loaded_level_section;
s_range g_render_clip_distances;
s_camera_observer_state_view g_camera_observer_cameras[k_local_player_limit];

/* The PC version clears and fills the results as one block. The matching build keeps player records
   separate to match the original's code for game_results_rearrange_players. */
s_game_results g_game_results;
#if !GAME_BUILD // in the PC version this is a field of g_game_results (game_results_object.h)
s_game_results_player_records g_game_results_player_records;
#endif

s_sound_globals *g_sound_globals_definition;
short g_scenario_loaded_structure = NONE;
s_physical_memory_globals g_physical_memory_stages;
byte g_network_time_is_fixed;
long g_network_time_fixed_value;
byte g_simulation_initialized;
s_simulation_world *g_simulation_shared_game;
s_simulation_world_owner *g_simulation_session_tracker;
s_checkpoint_sequence_globals g_checkpoint_sequence_globals = { _checkpoint_stage_idle, 0, 0, 0, NONE };
byte *g_camera_scripting_enabled;
long *g_camera_observer_saved_clusters;
s_record_pool *g_object_looping_sounds;
s_record_pool *g_decals;
s_record_pool *g_level_multiplayer_handles;
s_record_pool *g_level_campaign_handles;
s_bink_globals g_movie_player_state;
s_decal_vertex_cache_view *g_decal_vertex_cache;
s_firing_position_owner_table *g_firing_position_owners;
c_data_allocator *g_game_state_allocator;
s_record_pool *g_cloths;
s_record_pool *g_object_widgets;

s_record_pool *g_prop_trackings;
// Define the whole record here. The macro exposes just its array of slots.
#undef g_player_slots
s_player_slots_storage g_player_slots;
s_random_globals *g_random_seeds;
s_device_group_globals g_device_groups;

short g_actor_behavior_result_none = NONE;
short g_actor_behavior_result_continue = -2;
short g_actor_behavior_result_abort = -3;
long g_actor_behavior_running_stamp = NONE;
s_reference g_firing_position_none = { NONE, NONE };
long g_actor_behavior_decision_stamp = NONE;
dword g_actor_behavior_state_mask;
dword g_actor_behavior_allowed_types[k_actor_behavior_allowed_type_word_count];
s_ai_globals *g_ai_shared_state;
s_record_pool *g_command_scripts;
s_record_pool *g_squads;

c_havok_fixed_memory *g_havok_scratch_pool;
s_record_pool *g_havok_components;
long *g_havok_object_count;
bool g_havok_components_enabled;
long g_game_language = NONE;

s_record_pool *g_prop_references;
s_record_pool *g_props;

#if GAME_BUILD // the matching build has this constant in a file that the PC version leaves out
extern long const g_sound_source_default_gain = 0;
#endif
