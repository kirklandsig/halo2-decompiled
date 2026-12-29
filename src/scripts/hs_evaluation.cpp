// @flags /O2 /Gr
/* The script interpreter looks up built-in functions here and converts their results for callers.
   Verbose evaluation formats values as text. Scripts can also wake sleeping threads here.
   The table g_hs_functions_table maps a compiled call's index to its signature.
   The signature gives the result type and identifies the evaluator, the function that runs the call.
   A special form can give the argument syntax in place of a list of argument types.
   The function hs_thread_return_value handles results near the end of the file. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "hs.h"
#include "hs_scheduler.h"
#include <string.h>
#include "hs_evaluation.h"
#include "actor_props.h"
#include "hs_script_execution.h"
#include "hs_game_evaluators.h"
#include "string_format.h"
#include "object_base_type.h"
#include "hs_returned_value.h"
#include "port_differences.h"

enum
{
	k_hs_enum_type_count = _hs_type_network_event - _hs_type_game_difficulty + 1,
	k_hs_primitive_formatter_count = _hs_type_string - _hs_type_boolean + 1,
	k_hs_builtin_function_count = 911,
	k_hs_team_count = 16,
	k_hs_actor_type_count = 20,
	k_hs_hud_corner_count = 6,	/* Five named positions and a trailing null pointer. */
	k_hs_model_state_count = 5,
	k_hs_network_event_count = 6
};

struct s_hs_enum_names
{
	long count;
	const char * const *names;
};

extern const char * const g_hs_game_difficulty_names[k_game_difficulty_count] =
{
	"easy", "normal", "heroic", "legendary"
};
extern const char * const g_hs_team_names[k_hs_team_count] =
{
	"default", "player", "human", "covenant", "flood", "sentinel", "heretic", "prophet",
	"unused8", "unused9", "unused10", "unused11", "unused12", "unused13", "unused14", "unused15"
};
static const char * const g_hs_actor_type_names[k_hs_actor_type_count] =
{
	"elite", "jackal", "grunt", "hunter", "engineer", "assassin",
	"player", "marine", "crew", "combat_form", "infection_form", "carrier_form",
	"monitor", "sentinel", "none", "mounted_weapon", "brute", g_actor_kind_prophet_name,
	"bugger", "juggernaut"
};
static const char * const g_hs_hud_corner_names[k_hs_hud_corner_count] =
{
	"top_left", "top_right", "bottom_left", "bottom_right", "center", 0
};
static const char * const g_hs_model_state_names[k_hs_model_state_count] =
{
	"standard", "minor damage", "medium damage", "major damage", "destroyed"
};
static const char * const g_hs_network_event_names[k_hs_network_event_count] =
{
	"verbose", "status", "message", "warning", "error", "critical"
};

/* The six enum types run from _hs_type_game_difficulty through _hs_type_network_event in type order. */
__declspec(align(8)) s_hs_enum_names const g_hs_symbolic_value_table[k_hs_enum_type_count] =
{
	{ k_game_difficulty_count, g_hs_game_difficulty_names },
	{ k_hs_team_count, g_hs_team_names },
	{ k_hs_actor_type_count, g_hs_actor_type_names },
	{ k_hs_hud_corner_count, g_hs_hud_corner_names },
	{ k_hs_model_state_count, g_hs_model_state_names },
	{ k_hs_network_event_count, g_hs_network_event_names }
};

// Writes "true" or "false" and terminates the text. The formatters need room for at least the terminator.
// @retail 0x208cc0
void __stdcall hs_boolean_format(long type, bool value, char *buffer, long maximum_count)
{
	if (value)
	{
		strncpy(buffer, "true", maximum_count);
	}
	else
	{
		strncpy(buffer, "false", maximum_count);
	}
	buffer[maximum_count - 1] = 0;
}

// Writes a real number as decimal text in the supplied buffer.
// The formatter receives the bits of a real in the integer slot used by t_hs_value_formatter.
// Both types share a stack slot on x86, but other platforms may pass them in different registers.
// @retail 0x208d10
void __stdcall hs_real_format(long type, long value, char *buffer, long maximum_count)
{
	string_format_bounded(buffer, maximum_count, "%f", (double)*(real *)&value);
}

// Writes a signed short as decimal text.
// @retail 0x208d40
void __stdcall hs_short_integer_format(long type, short value, char *buffer, long maximum_count)
{
	string_format_bounded(buffer, maximum_count, "%d", (long)value);
}

// Writes a signed long as decimal text.
// @retail 0x208d70
void __stdcall hs_long_integer_format(long type, long value, char *buffer, long maximum_count)
{
	string_format_bounded(buffer, maximum_count, "%ld", value);
}

// Copies the string, truncating it if necessary to leave a terminator.
// @retail 0x208da0
void __stdcall hs_string_format(long type, const char *value, char *buffer, long maximum_count)
{
	strncpy(buffer, value, maximum_count);
	buffer[maximum_count - 1] = 0;
}

// Writes the name of an enumerated value. The caller supplies a type and value with a name.
// @retail 0x208dd0
void __stdcall hs_enum_format(short type, short value, char *buffer, long maximum_count)
{
	strncpy(buffer, g_hs_symbolic_value_table[type - _hs_type_game_difficulty].names[value], maximum_count);
	buffer[maximum_count - 1] = 0;
}

typedef void (__stdcall *t_hs_value_formatter)(long, long, char *, long);

/* Nothing in the source reads this list or the next one. Verbose evaluation looks up the formatter in
   g_hs_value_formatters_table in hs_script_execution.cpp, which has an entry for every script type.
   These two lists mirror the populated ranges of that full table. */
t_hs_value_formatter g_hs_primitive_value_formatters[k_hs_primitive_formatter_count] =
{
	(t_hs_value_formatter)hs_boolean_format,
	(t_hs_value_formatter)hs_real_format,
	(t_hs_value_formatter)hs_short_integer_format,
	(t_hs_value_formatter)hs_long_integer_format,
	(t_hs_value_formatter)hs_string_format,
};

/* All six enum types share a formatter that looks up the name by type and value. */
t_hs_value_formatter g_hs_enum_value_formatters[k_hs_enum_type_count] =
{
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
	(t_hs_value_formatter)hs_enum_format,
};

typedef long (__stdcall *t_hs_type_cast_proc)(long value);

s_record_pool *g_hs_threads;

/* Compiled expressions select a function by position, so even the empty functions need slots.
   Each signature gives the return type. Slot 3 (conditional pairs) has a null evaluator.
   The table holds non-const pointers, but the interpreter only reads the signatures.
   Slot 910 stores just its three parameter types after the common fields.
   The brackets at the head of each group give the function indices of its entries. */
s_hs_builtin_signature *g_hs_functions_table[k_hs_builtin_function_count] =
{
	// [0 to 27] Control flow, logic, arithmetic, comparisons, sleeping, waking and verbose evaluation
	(s_hs_builtin_signature *)&g_hs_sequence_signature,
	(s_hs_builtin_signature *)&g_hs_random_sequence_signature,
	(s_hs_builtin_signature *)&g_hs_conditional_branch_signature,
	(s_hs_builtin_signature *)&g_hs_conditional_pairs_signature,
	(s_hs_builtin_signature *)&g_hs_assignment_signature,
	(s_hs_builtin_signature *)&g_hs_logical_and_signature,
	(s_hs_builtin_signature *)&g_hs_logical_or_signature,
	(s_hs_builtin_signature *)&g_hs_addition_signature,
	(s_hs_builtin_signature *)&g_hs_subtraction_signature,
	(s_hs_builtin_signature *)&g_hs_multiplication_signature,
	(s_hs_builtin_signature *)&g_hs_division_signature,
	(s_hs_builtin_signature *)&g_hs_minimum_signature,
	(s_hs_builtin_signature *)&g_hs_maximum_signature,
	(s_hs_builtin_signature *)&g_hs_equality_signature,
	(s_hs_builtin_signature *)&g_hs_inequality_signature,
	(s_hs_builtin_signature *)&g_hs_greater_than_signature,
	(s_hs_builtin_signature *)&g_hs_less_than_signature,
	(s_hs_builtin_signature *)&g_hs_greater_or_equal_signature,
	(s_hs_builtin_signature *)&g_hs_less_or_equal_signature,
	(s_hs_builtin_signature *)&g_hs_script_delay_signature,
	(s_hs_builtin_signature *)&g_hs_script_suspend_signature,
	(s_hs_builtin_signature *)&g_hs_condition_wait_signature,
	(s_hs_builtin_signature *)&g_hs_wake_script_signature,
	(s_hs_builtin_signature *)&g_hs_verbose_expression_signature,
	(s_hs_builtin_signature *)&g_hs_unit_filter_signature,
	(s_hs_builtin_signature *)&g_hs_boolean_negation_signature,
	(s_hs_builtin_signature *)&g_hs_real_clamp_signature,
	(s_hs_builtin_signature *)&g_hs_discard_string_signature,

	// [28 to 45] Players, trigger volumes, object lists, effects and damage
	(s_hs_builtin_signature *)&g_hs_player_units_signature,
	(s_hs_builtin_signature *)&g_hs_enable_kill_volume_signature,
	(s_hs_builtin_signature *)&g_hs_disable_kill_volume_signature,
	(s_hs_builtin_signature *)&g_hs_teleport_outside_players_signature,
	(s_hs_builtin_signature *)&g_hs_volume_has_object_signature,
	(s_hs_builtin_signature *)&g_hs_volume_has_any_signature,
	(s_hs_builtin_signature *)&g_hs_volume_has_all_signature,
	(s_hs_builtin_signature *)&g_hs_volume_objects_signature,
	(s_hs_builtin_signature *)&g_hs_typed_volume_objects_signature,
	(s_hs_builtin_signature *)&g_hs_list_element_signature,
	(s_hs_builtin_signature *)&g_hs_list_count_signature,
	(s_hs_builtin_signature *)&g_hs_living_count_signature,
	(s_hs_builtin_signature *)&g_hs_flag_effect_signature,
	(s_hs_builtin_signature *)&g_hs_marker_effect_signature,
	(s_hs_builtin_signature *)&g_hs_flag_damage_signature,
	(s_hs_builtin_signature *)&g_hs_single_target_hit_builtin,
	(s_hs_builtin_signature *)&g_hs_list_damage_signature,
	(s_hs_builtin_signature *)&g_hs_local_player_damage_signature,

	// [46 to 116] Object creation, deletion and properties
	(s_hs_builtin_signature *)&g_hs_object_creation_signature,
	(s_hs_builtin_signature *)&g_hs_forced_creation_signature,
	(s_hs_builtin_signature *)&g_hs_object_recreation_signature,
	(s_hs_builtin_signature *)&g_hs_create_by_substring_signature,
	(s_hs_builtin_signature *)&g_hs_force_substring_creation_signature,
	(s_hs_builtin_signature *)&g_hs_recreate_by_substring_signature,
	(s_hs_builtin_signature *)&g_hs_object_deletion_signature,
	(s_hs_builtin_signature *)&g_hs_delete_by_substring_signature,
	(s_hs_builtin_signature *)&g_hs_delete_all_objects_signature,
	(s_hs_builtin_signature *)&g_hs_delete_by_type_signature,
	(s_hs_builtin_signature *)&g_hs_delete_by_definition_signature,
	(s_hs_builtin_signature *)&g_hs_object_visibility_signature,
	(s_hs_builtin_signature *)&g_hs_object_shadows_signature,
	(s_hs_builtin_signature *)&g_hs_set_global_value_signature,
	(s_hs_builtin_signature *)&g_hs_blend_named_value_signature,
	(s_hs_builtin_signature *)&g_hs_clear_named_value_signature,
	(s_hs_builtin_signature *)&g_hs_clear_object_values_signature,
	(s_hs_builtin_signature *)&g_hs_object_physics_signature,
	(s_hs_builtin_signature *)&g_hs_object_phantom_minimum_power_signature,
	(s_hs_builtin_signature *)&g_hs_object_wake_signature,
	(s_hs_builtin_signature *)&g_hs_actor_firing_block_signature,
	(s_hs_builtin_signature *)&g_hs_actor_melee_restriction_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_68_signature,
	(s_hs_builtin_signature *)&g_hs_object_body_vitality_signature,
	(s_hs_builtin_signature *)&g_hs_object_shield_vitality_signature,
	(s_hs_builtin_signature *)&g_hs_object_fade_signature,
	(s_hs_builtin_signature *)&g_hs_physics_on_detach_signature,
	(s_hs_builtin_signature *)&g_hs_object_parent_signature,
	(s_hs_builtin_signature *)&g_hs_attach_objects_signature,
	(s_hs_builtin_signature *)&g_hs_marker_child_signature,
	(s_hs_builtin_signature *)&g_hs_detach_object_signature,
	(s_hs_builtin_signature *)&g_hs_object_scale_signature,
	(s_hs_builtin_signature *)&g_hs_object_forward_speed_signature,
	(s_hs_builtin_signature *)&g_hs_object_local_velocity_signature,
	(s_hs_builtin_signature *)&g_hs_delete_on_deactivation_signature,
	(s_hs_builtin_signature *)&g_hs_discard_object_integer_signature,
	(s_hs_builtin_signature *)&g_hs_has_missing_markers_signature,
	(s_hs_builtin_signature *)&g_hs_missing_marker_count_signature,
	(s_hs_builtin_signature *)&g_hs_region_damage_signature,
	(s_hs_builtin_signature *)&g_hs_object_prevent_death_signature,
	(s_hs_builtin_signature *)&g_hs_vitality_floor_test_signature,
	(s_hs_builtin_signature *)&g_hs_garbage_collection_signature,
	(s_hs_builtin_signature *)&g_hs_forced_collection_signature,
	(s_hs_builtin_signature *)&g_hs_abandoned_object_cleanup_signature,
	(s_hs_builtin_signature *)&g_hs_objects_disable_damage_signature,
	(s_hs_builtin_signature *)&g_hs_objects_enable_damage_signature,
	(s_hs_builtin_signature *)&g_hs_disable_distance_fading_signature,
	(s_hs_builtin_signature *)&g_hs_object_collision_exclusion_signature,
	(s_hs_builtin_signature *)&g_hs_object_all_clusters_signature,
	(s_hs_builtin_signature *)&g_hs_object_scripted_lighting_signature,
	(s_hs_builtin_signature *)&g_hs_primary_light_signature,
	(s_hs_builtin_signature *)&g_hs_secondary_light_signature,
	(s_hs_builtin_signature *)&g_hs_ambient_light_signature,
	(s_hs_builtin_signature *)&g_hs_preload_objects_signature,
	(s_hs_builtin_signature *)&g_hs_preload_objects_alias_signature,
	(s_hs_builtin_signature *)&g_hs_objects_nontexture_preload_signature,
	(s_hs_builtin_signature *)&g_hs_preload_definition_signature,
	(s_hs_builtin_signature *)&g_hs_definition_nontexture_preload_signature,
	(s_hs_builtin_signature *)&g_hs_preload_definition_alias_signature,
	(s_hs_builtin_signature *)&g_hs_place_at_flag_builtin,
	(s_hs_builtin_signature *)&g_hs_object_orientation_signature,
	(s_hs_builtin_signature *)&g_hs_set_shield_fraction_signature,
	(s_hs_builtin_signature *)&g_hs_shield_stun_signature,
	(s_hs_builtin_signature *)&g_hs_suspend_shield_recharge_signature,
	(s_hs_builtin_signature *)&g_hs_set_region_permutation_signature,
	(s_hs_builtin_signature *)&g_hs_set_region_state_signature,
	(s_hs_builtin_signature *)&g_hs_can_see_object_signature,
	(s_hs_builtin_signature *)&g_hs_can_see_flag_signature,
	(s_hs_builtin_signature *)&g_hs_object_distance_signature,
	(s_hs_builtin_signature *)&g_hs_flag_distance_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_116_signature,

	// [117 to 183] Resources, physics and recorded motion
	(s_hs_builtin_signature *)&g_hs_cluster_resources_signature,
	(s_hs_builtin_signature *)&g_hs_shader_resources_signature,
	(s_hs_builtin_signature *)&g_hs_bitmap_resources_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_120_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_121_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_122_signature,
	(s_hs_builtin_signature *)&g_hs_objective_list_signature,
	(s_hs_builtin_signature *)&g_hs_random_short_signature,
	(s_hs_builtin_signature *)&g_hs_random_real_signature,
	(s_hs_builtin_signature *)&g_hs_physics_reset_signature,
	(s_hs_builtin_signature *)&g_hs_gravity_scale_signature,
	(s_hs_builtin_signature *)&g_hs_medium_velocity_signature,
	(s_hs_builtin_signature *)&g_hs_ground_adhesion_delay_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_130_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_131_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_132_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_133_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_134_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_135_signature,
	(s_hs_builtin_signature *)&g_hs_surface_breaking_signature,
	(s_hs_builtin_signature *)&g_hs_restore_surfaces_signature,
	(s_hs_builtin_signature *)&g_hs_unit_play_recording_signature,
	(s_hs_builtin_signature *)&g_hs_recording_delete_unit_signature,
	(s_hs_builtin_signature *)&g_hs_recording_freeze_vehicle_signature,
	(s_hs_builtin_signature *)&g_hs_unit_stop_recording_signature,
	(s_hs_builtin_signature *)&g_hs_recording_frames_left_signature,
	(s_hs_builtin_signature *)&g_hs_set_lights_enabled_signature,
	(s_hs_builtin_signature *)&g_hs_set_object_camera_signature,
	(s_hs_builtin_signature *)&g_hs_clear_object_camera_signature,
	(s_hs_builtin_signature *)&g_hs_shadow_marker_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_147_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_148_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_149_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_150_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_151_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_152_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_153_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_154_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_155_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_156_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_157_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_158_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_159_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_160_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_161_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_162_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_163_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_164_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_165_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_166_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_167_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_168_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_169_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_170_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_171_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_172_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_173_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_174_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_175_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_176_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_177_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_178_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_179_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_180_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_181_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_182_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_183_signature,

	// [184 to 209] Scenery animations, unit actions, unit animations and cutscene switches
	(s_hs_builtin_signature *)&g_hs_scenery_play_animation_signature,
	(s_hs_builtin_signature *)&g_hs_scenery_loop_animation_signature,
	(s_hs_builtin_signature *)&g_hs_scenery_play_relative_signature,
	(s_hs_builtin_signature *)&g_hs_scenery_loop_relative_signature,
	(s_hs_builtin_signature *)&g_hs_scenery_start_frame_signature,
	(s_hs_builtin_signature *)&g_hs_scenery_default_animation_signature,
	(s_hs_builtin_signature *)&g_hs_scenery_frames_left_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_191_signature,
	(s_hs_builtin_signature *)&g_hs_unit_export_alive_signature,
	(s_hs_builtin_signature *)&g_hs_unit_fade_camouflage_signature,
	(s_hs_builtin_signature *)&g_hs_unit_open_signature,
	(s_hs_builtin_signature *)&g_hs_unit_close_signature,
	(s_hs_builtin_signature *)&g_hs_unit_request_kill_signature,
	(s_hs_builtin_signature *)&g_hs_unit_reactionless_kill_signature,
	(s_hs_builtin_signature *)&g_hs_unit_is_spawning_squad_signature,
	(s_hs_builtin_signature *)&g_hs_unit_animation_time_signature,
	(s_hs_builtin_signature *)&g_hs_unit_stop_animation_signature,
	(s_hs_builtin_signature *)&g_hs_unit_play_animation_signature,
	(s_hs_builtin_signature *)&g_hs_unit_loop_animation_signature,
	(s_hs_builtin_signature *)&g_hs_unit_play_relative_signature,
	(s_hs_builtin_signature *)&g_hs_unit_loop_relative_signature,
	(s_hs_builtin_signature *)&g_hs_units_play_animation_signature,
	(s_hs_builtin_signature *)&g_hs_unit_start_frame_signature,
	(s_hs_builtin_signature *)&g_hs_unit_animation_playing_signature,
	(s_hs_builtin_signature *)&g_hs_animation_hold_end_signature,
	(s_hs_builtin_signature *)&g_hs_sound_curve_filter_signature,

	// [210 to 252] Units, vehicles and weapons
	(s_hs_builtin_signature *)&g_hs_unit_set_controlled_signature,
	(s_hs_builtin_signature *)&g_hs_unit_team_signature,
	(s_hs_builtin_signature *)&g_hs_unit_stationary_turn_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_player_entry_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_entry_blocked_signature,
	(s_hs_builtin_signature *)&g_hs_unit_restrict_damage_signature,
	(s_hs_builtin_signature *)&g_hs_unit_enter_seat_signature,
	(s_hs_builtin_signature *)&g_hs_unit_boarding_request_signature,
	(s_hs_builtin_signature *)&g_hs_unit_indexed_channel_signature,
	(s_hs_builtin_signature *)&g_hs_unit_named_channel_signature,
	(s_hs_builtin_signature *)&g_hs_unit_blend_channel_signature,
	(s_hs_builtin_signature *)&g_hs_unit_follow_gaze_signature,
	(s_hs_builtin_signature *)&g_hs_unit_is_seated_signature,
	(s_hs_builtin_signature *)&g_hs_seat_list_test_signature,
	(s_hs_builtin_signature *)&g_hs_seat_has_unit_signature,
	(s_hs_builtin_signature *)&g_hs_unit_alternate_camera_signature,
	(s_hs_builtin_signature *)&g_hs_unit_request_exit_signature,
	(s_hs_builtin_signature *)&g_hs_unit_exit_mode_signature,
	(s_hs_builtin_signature *)&g_hs_unit_health_limits_signature,
	(s_hs_builtin_signature *)&g_hs_objects_health_limits_signature,
	(s_hs_builtin_signature *)&g_hs_unit_set_vitality_signature,
	(s_hs_builtin_signature *)&g_hs_objects_set_vitality_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_load_units_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_unload_units_signature,
	(s_hs_builtin_signature *)&g_hs_unit_animation_mode_signature,
	(s_hs_builtin_signature *)&g_hs_player_force_melee_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_riders_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_driver_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_gunner_signature,
	(s_hs_builtin_signature *)&g_hs_unit_body_vitality_signature,
	(s_hs_builtin_signature *)&g_hs_unit_shield_vitality_signature,
	(s_hs_builtin_signature *)&g_hs_unit_grenade_count_signature,
	(s_hs_builtin_signature *)&g_hs_unit_has_weapon_signature,
	(s_hs_builtin_signature *)&g_hs_unit_weapon_equipped_signature,
	(s_hs_builtin_signature *)&g_hs_unit_lower_weapon_signature,
	(s_hs_builtin_signature *)&g_hs_unit_raise_weapon_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_246_signature,
	(s_hs_builtin_signature *)&g_hs_units_delete_drops_signature,
	(s_hs_builtin_signature *)&g_hs_units_hit_reactions_signature,
	(s_hs_builtin_signature *)&g_hs_unit_stop_motion_signature,
	(s_hs_builtin_signature *)&g_hs_unit_starting_profile_signature,
	(s_hs_builtin_signature *)&g_hs_weapon_force_trigger_signature,
	(s_hs_builtin_signature *)&g_hs_weapon_enable_output_signature,

	// [253 to 277] Devices and doors
	(s_hs_builtin_signature *)&g_hs_machine_lock_override_signature,
	(s_hs_builtin_signature *)&g_hs_device_change_power_signature,
	(s_hs_builtin_signature *)&g_hs_device_get_power_signature,
	(s_hs_builtin_signature *)&g_hs_device_request_position_signature,
	(s_hs_builtin_signature *)&g_hs_device_get_position_signature,
	(s_hs_builtin_signature *)&g_hs_device_snap_position_signature,
	(s_hs_builtin_signature *)&g_hs_device_group_value_signature,
	(s_hs_builtin_signature *)&g_hs_device_group_request_signature,
	(s_hs_builtin_signature *)&g_hs_device_group_snap_signature,
	(s_hs_builtin_signature *)&g_hs_machine_one_sided_signature,
	(s_hs_builtin_signature *)&g_hs_door_auto_open_signature,
	(s_hs_builtin_signature *)&g_hs_door_auto_close_signature,
	(s_hs_builtin_signature *)&g_hs_device_group_limit_signature,
	(s_hs_builtin_signature *)&g_hs_device_position_animation_signature,
	(s_hs_builtin_signature *)&g_hs_device_power_animation_signature,
	(s_hs_builtin_signature *)&g_hs_device_animate_position_signature,
	(s_hs_builtin_signature *)&g_hs_device_animate_power_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_270_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_271_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_272_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_273_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_274_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_275_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_276_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_277_signature,

	// [278 to 338] AI actors, squads and orders
	(s_hs_builtin_signature *)&g_hs_ai_set_enabled_signature,
	(s_hs_builtin_signature *)&g_hs_ai_is_enabled_signature,
	(s_hs_builtin_signature *)&g_hs_ai_allow_grenades_signature,
	(s_hs_builtin_signature *)&g_hs_ai_allow_vocalizations_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_282_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_283_signature,
	(s_hs_builtin_signature *)&g_hs_ai_get_object_signature,
	(s_hs_builtin_signature *)&g_hs_ai_get_unit_signature,
	(s_hs_builtin_signature *)&g_hs_ai_attach_unit_signature,
	(s_hs_builtin_signature *)&g_hs_ai_attach_list_signature,
	(s_hs_builtin_signature *)&g_hs_ai_detach_unit_signature,
	(s_hs_builtin_signature *)&g_hs_ai_detach_list_signature,
	(s_hs_builtin_signature *)&g_hs_ai_spawn_signature,
	(s_hs_builtin_signature *)&g_hs_ai_spawn_counted_signature,
	(s_hs_builtin_signature *)&g_hs_ai_spawn_aboard_signature,
	(s_hs_builtin_signature *)&g_hs_ai_prevent_death_signature,
	(s_hs_builtin_signature *)&g_hs_ai_vitality_floor_signature,
	(s_hs_builtin_signature *)&g_hs_ai_kill_signature,
	(s_hs_builtin_signature *)&g_hs_ai_reactionless_kill_signature,
	(s_hs_builtin_signature *)&g_hs_ai_erase_signature,
	(s_hs_builtin_signature *)&g_hs_ai_erase_all_signature,
	(s_hs_builtin_signature *)&g_hs_ai_allow_cleanup_signature,
	(s_hs_builtin_signature *)&g_hs_discard_inputs_300_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_301_signature,
	(s_hs_builtin_signature *)&g_hs_ai_set_deaf_signature,
	(s_hs_builtin_signature *)&g_hs_ai_set_blindness_signature,
	(s_hs_builtin_signature *)&g_hs_ai_reveal_actors_signature,
	(s_hs_builtin_signature *)&g_hs_ai_reveal_object_signature,
	(s_hs_builtin_signature *)&g_hs_ai_set_camouflage_signature,
	(s_hs_builtin_signature *)&g_hs_ai_close_approach_signature,
	(s_hs_builtin_signature *)&g_hs_ai_transfer_squad_signature,
	(s_hs_builtin_signature *)&g_hs_ai_create_alliance_signature,
	(s_hs_builtin_signature *)&g_hs_ai_remove_alliance_signature,
	(s_hs_builtin_signature *)&g_hs_ai_actor_control_signature,
	(s_hs_builtin_signature *)&g_hs_ai_list_control_signature,
	(s_hs_builtin_signature *)&g_hs_ai_ignore_units_signature,
	(s_hs_builtin_signature *)&g_hs_ai_target_priority_signature,
	(s_hs_builtin_signature *)&g_hs_ai_relocate_disabled_signature,
	(s_hs_builtin_signature *)&g_hs_ai_replenish_signature,
	(s_hs_builtin_signature *)&g_hs_ai_keep_active_signature,
	// hs_ai_set_unassigned_actor_flag sets or clears the flag while the unit's actor is unassigned.
	(s_hs_builtin_signature *)&g_hs_ai_set_unassigned_actor_flag_signature,
	(s_hs_builtin_signature *)&g_hs_discard_inputs_319_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_320_signature,
	(s_hs_builtin_signature *)&g_hs_ai_enable_pursuit_signature,
	(s_hs_builtin_signature *)&g_hs_ai_set_team_signature,
	(s_hs_builtin_signature *)&g_hs_discard_inputs_323_signature,
	// hs_ai_query_return_false evaluates the AI argument first.
	(s_hs_builtin_signature *)&g_hs_ai_query_return_false_signature,
	(s_hs_builtin_signature *)&g_hs_ai_combatants_signature,
	(s_hs_builtin_signature *)&g_hs_ai_population_signature,
	(s_hs_builtin_signature *)&g_hs_ai_units_per_actor_signature,
	(s_hs_builtin_signature *)&g_hs_ai_vitality_signature,
	(s_hs_builtin_signature *)&g_hs_ai_swarm_count_signature,
	(s_hs_builtin_signature *)&g_hs_ai_nonswarm_count_signature,
	(s_hs_builtin_signature *)&g_hs_ai_objects_signature,
	(s_hs_builtin_signature *)&g_hs_alliance_is_broken_signature,
	(s_hs_builtin_signature *)&g_hs_ai_assign_orders_signature,
	(s_hs_builtin_signature *)&g_hs_ai_spawn_count_signature,
	(s_hs_builtin_signature *)&g_hs_ai_from_object_signature,
	(s_hs_builtin_signature *)&g_hs_ai_trigger_test_signature,
	// hs_return_constant_false takes no arguments.
	(s_hs_builtin_signature *)&g_hs_constant_false_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_338_signature,

	// [339 to 364] AI vehicles, flocks and dialogue
	(s_hs_builtin_signature *)&g_hs_ai_actor_transport_signature,
	(s_hs_builtin_signature *)&g_hs_ai_starting_vehicle_signature,
	(s_hs_builtin_signature *)&g_hs_ai_reserve_seat_signature,
	(s_hs_builtin_signature *)&g_hs_reserve_all_seats_signature,
	(s_hs_builtin_signature *)&g_hs_ai_board_seats_signature,
	(s_hs_builtin_signature *)&g_hs_ai_board_vehicle_signature,
	(s_hs_builtin_signature *)&g_hs_ai_load_seats_signature,
	(s_hs_builtin_signature *)&g_hs_ai_load_vehicle_signature,
	(s_hs_builtin_signature *)&g_hs_ai_squad_boarding_signature,
	(s_hs_builtin_signature *)&g_hs_ai_exit_seats_signature,
	(s_hs_builtin_signature *)&g_hs_ai_exit_vehicles_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_is_overturned_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_request_flip_signature,
	(s_hs_builtin_signature *)&g_hs_ai_maximum_alertness_signature,
	(s_hs_builtin_signature *)&g_hs_flock_activate_signature,
	(s_hs_builtin_signature *)&g_hs_flock_deactivate_signature,
	(s_hs_builtin_signature *)&g_hs_flock_create_signature,
	(s_hs_builtin_signature *)&g_hs_flock_delete_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_357_signature,
	(s_hs_builtin_signature *)&g_hs_ai_request_cover_signature,
	(s_hs_builtin_signature *)&g_hs_ai_speak_signature,
	(s_hs_builtin_signature *)&g_hs_ai_address_player_signature,
	(s_hs_builtin_signature *)&g_hs_object_speak_signature,
	(s_hs_builtin_signature *)&g_hs_ai_solo_scene_signature,
	(s_hs_builtin_signature *)&g_hs_ai_pair_scene_signature,
	(s_hs_builtin_signature *)&g_hs_ai_trio_scene_signature,

	// [365 to 391] Command scripts and movement
	(s_hs_builtin_signature *)&g_hs_ai_replace_scripts_signature,
	(s_hs_builtin_signature *)&g_hs_ai_enqueue_script_signature,
	(s_hs_builtin_signature *)&g_hs_ai_push_script_signature,
	(s_hs_builtin_signature *)&g_hs_ai_pair_script_signature,
	(s_hs_builtin_signature *)&g_hs_ai_trio_script_signature,
	(s_hs_builtin_signature *)&g_hs_ai_script_running_signature,
	(s_hs_builtin_signature *)&g_hs_ai_script_queued_signature,
	(s_hs_builtin_signature *)&g_hs_ai_script_count_signature,
	(s_hs_builtin_signature *)&g_hs_command_select_role_signature,
	(s_hs_builtin_signature *)&g_hs_command_select_participant_signature,
	(s_hs_builtin_signature *)&g_hs_command_transfer_replace_signature,
	(s_hs_builtin_signature *)&g_hs_command_transfer_push_signature,
	(s_hs_builtin_signature *)&g_hs_command_transfer_enqueue_signature,
	(s_hs_builtin_signature *)&g_hs_command_approach_point_signature,
	(s_hs_builtin_signature *)&g_hs_command_approach_radius_signature,
	(s_hs_builtin_signature *)&g_hs_command_approach_turn_signature,
	(s_hs_builtin_signature *)&g_hs_approach_turn_radius_signature,
	(s_hs_builtin_signature *)&g_hs_command_fly_through_signature,
	(s_hs_builtin_signature *)&g_hs_command_fly_through_radius_signature,
	(s_hs_builtin_signature *)&g_hs_command_move_point_signature,
	(s_hs_builtin_signature *)&g_hs_command_move_speed_signature,
	(s_hs_builtin_signature *)&g_hs_command_move_to_and_pass_signature,
	(s_hs_builtin_signature *)&g_hs_command_move_to_and_pass_at_speed_signature,
	(s_hs_builtin_signature *)&g_hs_command_move_and_face_signature,
	(s_hs_builtin_signature *)&g_hs_command_start_move_signature,
	(s_hs_builtin_signature *)&g_hs_command_move_nearest_signature,
	(s_hs_builtin_signature *)&g_hs_command_is_following_path_signature,

	// [392 to 424] Looking, aiming, combat, sounds and animations
	(s_hs_builtin_signature *)&g_hs_command_look_point_signature,
	(s_hs_builtin_signature *)&g_hs_command_look_player_signature,
	(s_hs_builtin_signature *)&g_hs_command_look_object_signature,
	(s_hs_builtin_signature *)&g_hs_command_aim_point_signature,
	(s_hs_builtin_signature *)&g_hs_command_aim_player_signature,
	(s_hs_builtin_signature *)&g_hs_command_aim_object_signature,
	(s_hs_builtin_signature *)&g_hs_command_face_point_signature,
	(s_hs_builtin_signature *)&g_hs_command_face_player_signature,
	(s_hs_builtin_signature *)&g_hs_command_face_object_signature,
	(s_hs_builtin_signature *)&g_hs_command_move_heading_signature,
	(s_hs_builtin_signature *)&g_hs_command_wait_signature,
	(s_hs_builtin_signature *)&g_hs_command_set_firing_signature,
	(s_hs_builtin_signature *)&g_hs_command_object_fire_signature,
	(s_hs_builtin_signature *)&g_hs_command_point_fire_signature,
	(s_hs_builtin_signature *)&g_hs_command_set_speed_signature,
	(s_hs_builtin_signature *)&g_hs_command_throw_grenade_signature,
	(s_hs_builtin_signature *)&g_hs_command_jump_angle_signature,
	(s_hs_builtin_signature *)&g_hs_command_jump_velocity_signature,
	(s_hs_builtin_signature *)&g_hs_command_dialogue_wait_signature,
	(s_hs_builtin_signature *)&g_hs_command_play_sound_signature,
	(s_hs_builtin_signature *)&g_hs_command_timed_sound_signature,
	(s_hs_builtin_signature *)&g_hs_command_scaled_sound_signature,
	(s_hs_builtin_signature *)&g_hs_command_stop_sound_signature,
	(s_hs_builtin_signature *)&g_hs_command_play_animation_signature,
	(s_hs_builtin_signature *)&g_hs_command_stop_animation_signature,
	(s_hs_builtin_signature *)&g_hs_command_speak_signature,
	(s_hs_builtin_signature *)&g_hs_command_kill_actor_signature,
	(s_hs_builtin_signature *)&g_hs_command_teleport_actor_signature,
	(s_hs_builtin_signature *)&g_hs_command_yield_integers_signature,
	(s_hs_builtin_signature *)&g_hs_command_animation_mode_signature,
	(s_hs_builtin_signature *)&g_hs_command_crouch_signature,
	(s_hs_builtin_signature *)&g_hs_command_timed_crouch_signature,
	(s_hs_builtin_signature *)&g_hs_command_yield_real_signature,

	// [425 to 448] Movement and behavior settings
	(s_hs_builtin_signature *)&g_hs_command_enter_vehicle_signature,
	(s_hs_builtin_signature *)&g_hs_command_run_behavior_signature,
	(s_hs_builtin_signature *)&g_hs_command_set_formation_signature,
	(s_hs_builtin_signature *)&g_hs_command_deploy_signature,
	(s_hs_builtin_signature *)&g_hs_command_approach_object_signature,
	(s_hs_builtin_signature *)&g_hs_command_follow_object_signature,
	(s_hs_builtin_signature *)&g_hs_command_approach_player_signature,
	(s_hs_builtin_signature *)&g_hs_command_follow_player_signature,
	(s_hs_builtin_signature *)&g_hs_command_stop_following_signature,
	(s_hs_builtin_signature *)&g_hs_command_ignore_obstacles_signature,
	(s_hs_builtin_signature *)&g_hs_command_flight_turn_signature,
	(s_hs_builtin_signature *)&g_hs_command_vehicle_speed_signature,
	(s_hs_builtin_signature *)&g_hs_command_boost_signature,
	(s_hs_builtin_signature *)&g_hs_command_alert_exit_signature,
	(s_hs_builtin_signature *)&g_hs_command_damage_exit_signature,
	(s_hs_builtin_signature *)&g_hs_command_alert_limit_signature,
	(s_hs_builtin_signature *)&g_hs_command_allow_targeting_signature,
	(s_hs_builtin_signature *)&g_hs_command_allow_looking_signature,
	(s_hs_builtin_signature *)&g_hs_command_allow_movement_signature,
	(s_hs_builtin_signature *)&g_hs_command_allow_vocalizations_signature,
	(s_hs_builtin_signature *)&g_hs_command_suppress_vocalizations_signature,
	(s_hs_builtin_signature *)&g_hs_command_set_style_signature,
	(s_hs_builtin_signature *)&g_hs_command_override_alertness_signature,
	(s_hs_builtin_signature *)&g_hs_command_retry_path_signature,

	// [449 to 467] Camera control
	(s_hs_builtin_signature *)&g_hs_camera_set_control_signature,
	(s_hs_builtin_signature *)&g_hs_camera_set_point_signature,
	(s_hs_builtin_signature *)&g_hs_camera_relative_point_signature,
	(s_hs_builtin_signature *)&g_hs_camera_animation_signature,
	(s_hs_builtin_signature *)&g_hs_camera_relative_animation_signature,
	(s_hs_builtin_signature *)&g_hs_camera_predict_frame_signature,
	(s_hs_builtin_signature *)&g_hs_camera_predict_point_signature,
	(s_hs_builtin_signature *)&g_hs_camera_first_person_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_457_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_458_signature,
	(s_hs_builtin_signature *)&g_hs_camera_duration_signature,
	(s_hs_builtin_signature *)&g_hs_camera_view_angle_signature,
	(s_hs_builtin_signature *)&g_hs_camera_constant_pan_signature,
	(s_hs_builtin_signature *)&g_hs_camera_profiled_pan_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_463_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_464_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_465_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_466_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_467_signature,

	// [468 to 507] Difficulty, focus and player input
	(s_hs_builtin_signature *)&g_hs_game_clamped_difficulty_signature,
	(s_hs_builtin_signature *)&g_hs_game_difficulty_signature,
	(s_hs_builtin_signature *)&g_hs_game_focus_object_signature,
	(s_hs_builtin_signature *)&g_hs_game_focus_point_signature,
	(s_hs_builtin_signature *)&g_hs_game_clear_focus_signature,
	(s_hs_builtin_signature *)&g_hs_players_reset_zoom_signature,
	(s_hs_builtin_signature *)&g_hs_players_enable_control_signature,
	(s_hs_builtin_signature *)&g_hs_player_look_only_signature,
	(s_hs_builtin_signature *)&g_hs_player_flashlight_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_camouflage_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_enable_look_signature,
	(s_hs_builtin_signature *)&g_hs_player_reset_actions_signature,
	(s_hs_builtin_signature *)&g_hs_player_jump_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_trigger_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_grenade_throw_signature,
	(s_hs_builtin_signature *)&g_hs_player_light_toggle_signature,
	(s_hs_builtin_signature *)&g_hs_player_zoom_request_signature,
	(s_hs_builtin_signature *)&g_hs_player_weapon_switch_signature,
	(s_hs_builtin_signature *)&g_hs_player_grenade_switch_signature,
	(s_hs_builtin_signature *)&g_hs_player_melee_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_primary_interaction_signature,
	(s_hs_builtin_signature *)&g_hs_player_confirm_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_cancel_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_looked_up_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_looked_down_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_turned_left_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_turned_right_signature,
	(s_hs_builtin_signature *)&g_hs_player_look_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_movement_query_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_pressed_start_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_pressed_back_signature,
	(s_hs_builtin_signature *)&g_hs_player_looking_up_signature,
	(s_hs_builtin_signature *)&g_hs_player_looking_down_signature,
	(s_hs_builtin_signature *)&g_hs_player_force_look_up_signature,
	(s_hs_builtin_signature *)&g_hs_player_force_look_down_signature,
	(s_hs_builtin_signature *)&g_hs_player_unlock_turning_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_pushed_stick_up_signature,
	(s_hs_builtin_signature *)&g_hs_player_has_pushed_stick_down_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_506_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_507_signature,

	// [508 to 551] Level section (BSP) changes and game speed
	(s_hs_builtin_signature *)&g_hs_bsp_switch_index_signature,
	(s_hs_builtin_signature *)&g_hs_bsp_switch_reference_signature,
	(s_hs_builtin_signature *)&g_hs_current_bsp_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_511_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_512_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_513_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_514_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_515_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_516_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_517_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_518_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_519_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_520_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_521_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_522_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_523_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_524_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_525_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_526_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_527_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_528_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_529_signature,
	(s_hs_builtin_signature *)&g_hs_game_speed_ramp_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_531_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_532_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_533_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_534_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_535_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_536_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_537_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_538_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_539_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_540_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_541_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_542_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_543_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_544_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_545_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_546_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_547_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_548_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_549_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_550_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_551_signature,

	// [552 to 584] Fades, cutscenes and game progress
	(s_hs_builtin_signature *)&g_hs_fade_from_color_signature,
	(s_hs_builtin_signature *)&g_hs_fade_to_color_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_begin_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_end_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_allow_revert_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_block_revert_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_set_letterbox_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_snap_letterbox_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_show_title_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_schedule_title_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_skip_placement_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_show_subtitle_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_564_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_565_signature,
	(s_hs_builtin_signature *)&g_hs_game_finish_signature,
	(s_hs_builtin_signature *)&g_hs_game_revert_countdown_signature,
	(s_hs_builtin_signature *)&g_hs_game_request_revert_signature,
	(s_hs_builtin_signature *)&g_hs_game_shared_campaign_signature,
	// hs_game_get_script_flag reads script_flag_570 from the current game.
	(s_hs_builtin_signature *)&g_hs_game_get_script_flag_signature,
	(s_hs_builtin_signature *)&g_hs_lights_set_switch_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_572_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_573_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_574_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_575_signature,
	(s_hs_builtin_signature *)&g_hs_load_default_core_signature,
	(s_hs_builtin_signature *)&g_hs_load_named_core_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_578_signature,
	(s_hs_builtin_signature *)&g_hs_discard_inputs_579_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_580_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_581_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_582_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_583_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_584_signature,

	// [585 to 594] Checkpoints
	(s_hs_builtin_signature *)&g_hs_checkpoint_can_save_signature,
	(s_hs_builtin_signature *)&g_hs_checkpoint_no_projectiles_or_dead_players_signature,
	(s_hs_builtin_signature *)&g_hs_checkpoint_combat_check_signature,
	(s_hs_builtin_signature *)&g_hs_checkpoint_request_signature,
	(s_hs_builtin_signature *)&g_hs_checkpoint_cancel_signature,
	(s_hs_builtin_signature *)&g_hs_checkpoint_wait_signature,
	(s_hs_builtin_signature *)&g_hs_checkpoint_force_signature,
	(s_hs_builtin_signature *)&g_hs_checkpoint_is_pending_signature,
	(s_hs_builtin_signature *)&g_hs_game_is_at_loaded_tick_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_594_signature,

	// [595 to 620] Sounds and sound effects
	(s_hs_builtin_signature *)&g_hs_sound_preload_signature,
	(s_hs_builtin_signature *)&g_hs_sound_play_multiple_signature,
	(s_hs_builtin_signature *)&g_hs_sound_play_impulse_signature,
	(s_hs_builtin_signature *)&g_hs_sound_impulse_gains_signature,
	(s_hs_builtin_signature *)&g_hs_sound_labeled_impulse_signature,
	(s_hs_builtin_signature *)&g_hs_sound_time_left_signature,
	(s_hs_builtin_signature *)&g_hs_sound_interval_remaining_signature,
	(s_hs_builtin_signature *)&g_hs_sound_permutation_time_signature,
	(s_hs_builtin_signature *)&g_hs_sound_end_impulse_signature,
	(s_hs_builtin_signature *)&g_hs_sound_angular_playback_signature,
	(s_hs_builtin_signature *)&g_hs_looping_sound_preload_signature,
	(s_hs_builtin_signature *)&g_hs_looping_sound_start_signature,
	(s_hs_builtin_signature *)&g_hs_looping_sound_stop_signature,
	(s_hs_builtin_signature *)&g_hs_looping_sound_fadeout_signature,
	(s_hs_builtin_signature *)&g_hs_looping_sound_scale_signature,
	(s_hs_builtin_signature *)&g_hs_looping_sound_alternate_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_611_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_612_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_613_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_614_signature,
	(s_hs_builtin_signature *)&g_hs_sound_class_gain_signature,
	(s_hs_builtin_signature *)&g_hs_sound_class_decibels_signature,
	(s_hs_builtin_signature *)&g_hs_sound_class_ducking_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_618_signature,
	(s_hs_builtin_signature *)&g_hs_sound_effect_start_signature,
	(s_hs_builtin_signature *)&g_hs_sound_effect_scale_signature,

	// [621 to 623] Vehicle motion and biped ragdoll death
	(s_hs_builtin_signature *)&g_hs_vehicle_fixed_motion_signature,
	// hs_vehicle_get_script_value returns zero for NONE.
	(s_hs_builtin_signature *)&g_hs_vehicle_get_script_value_signature,
	(s_hs_builtin_signature *)&g_hs_biped_ragdoll_death_signature,

	// [624 to 663] HUD, waypoints and camera shake
	(s_hs_builtin_signature *)&g_hs_hud_fade_signature,
	(s_hs_builtin_signature *)&g_hs_hud_visibility_signature,
	(s_hs_builtin_signature *)&g_hs_hud_enable_tutorials_signature,
	(s_hs_builtin_signature *)&g_hs_hud_enable_messages_signature,
	(s_hs_builtin_signature *)&g_hs_hud_tutorial_highlight_signature,
	(s_hs_builtin_signature *)&g_hs_hud_highlight_restart_signature,
	(s_hs_builtin_signature *)&g_hs_hud_hint_override_signature,
	(s_hs_builtin_signature *)&g_hs_hud_hint_text_signature,
	(s_hs_builtin_signature *)&g_hs_hud_enable_hints_signature,
	(s_hs_builtin_signature *)&g_hs_hud_toggle_hint_signature,
	(s_hs_builtin_signature *)&g_hs_hud_crouch_hint_signature,
	(s_hs_builtin_signature *)&g_hs_hud_priority_hint_signature,
	(s_hs_builtin_signature *)&g_hs_player_mark_flag_signature,
	(s_hs_builtin_signature *)&g_hs_player_mark_object_signature,
	(s_hs_builtin_signature *)&g_hs_team_mark_flag_signature,
	(s_hs_builtin_signature *)&g_hs_team_mark_object_signature,
	(s_hs_builtin_signature *)&g_hs_player_unmark_flag_signature,
	(s_hs_builtin_signature *)&g_hs_player_unmark_object_signature,
	(s_hs_builtin_signature *)&g_hs_team_unmark_flag_signature,
	(s_hs_builtin_signature *)&g_hs_team_unmark_object_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_644_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_645_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_646_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_647_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_648_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_649_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_650_signature,
	(s_hs_builtin_signature *)&g_hs_camera_shake_translation_signature,
	(s_hs_builtin_signature *)&g_hs_camera_shake_rotation_signature,
	(s_hs_builtin_signature *)&g_hs_camera_shake_rumble_signature,
	(s_hs_builtin_signature *)&g_hs_camera_shake_start_signature,
	(s_hs_builtin_signature *)&g_hs_camera_shake_stop_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_656_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_657_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_658_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_659_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_660_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_661_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_662_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_663_signature,

	// [664 to 703] Messages and timers
	(s_hs_builtin_signature *)&g_hs_hud_clear_messages_signature,
	(s_hs_builtin_signature *)&g_hs_hud_set_tutorial_signature,
	(s_hs_builtin_signature *)&g_hs_hud_start_message_signature,
	(s_hs_builtin_signature *)&g_hs_hud_timer_start_signature,
	(s_hs_builtin_signature *)&g_hs_hud_secondary_time_signature,
	(s_hs_builtin_signature *)&g_hs_hud_timer_position_signature,
	(s_hs_builtin_signature *)&g_hs_hud_timer_enable_signature,
	(s_hs_builtin_signature *)&g_hs_hud_timer_pause_signature,
	(s_hs_builtin_signature *)&g_hs_hud_timer_remaining_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_673_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_674_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_675_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_676_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_677_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_678_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_679_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_680_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_681_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_682_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_683_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_684_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_685_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_686_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_687_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_688_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_689_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_690_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_691_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_692_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_693_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_694_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_695_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_696_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_697_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_698_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_699_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_700_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_701_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_702_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_703_signature,

	// [704 to 725] Screen effects
	(s_hs_builtin_signature *)&g_hs_effect_channel_scale_signature,
	(s_hs_builtin_signature *)&g_hs_effect_begin_signature,
	(s_hs_builtin_signature *)&g_hs_effect_depth_blur_signature,
	(s_hs_builtin_signature *)&g_hs_effect_frame_fade_signature,
	(s_hs_builtin_signature *)&g_hs_effect_fade_exponent_signature,
	(s_hs_builtin_signature *)&g_hs_effect_reset_signature,
	(s_hs_builtin_signature *)&g_hs_effect_near_depth_signature,
	(s_hs_builtin_signature *)&g_hs_effect_far_depth_signature,
	(s_hs_builtin_signature *)&g_hs_effect_start_blend_signature,
	(s_hs_builtin_signature *)&g_hs_effect_set_bitmap_signature,
	(s_hs_builtin_signature *)&g_hs_effect_enable_bitmap_signature,
	(s_hs_builtin_signature *)&g_hs_effect_set_colors_signature,
	(s_hs_builtin_signature *)&g_hs_effect_disable_colors_signature,
	(s_hs_builtin_signature *)&g_hs_effect_animate_value_signature,
	(s_hs_builtin_signature *)&g_hs_set_paired_flags_signature,
	(s_hs_builtin_signature *)&g_hs_discard_three_reals_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_720_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_721_signature,
	// hs_return_constant_false takes no arguments.
	(s_hs_builtin_signature *)&g_hs_constant_false_alias_signature,
	(s_hs_builtin_signature *)&g_hs_discard_long_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_724_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_725_signature,

	// [726 to 778] Player settings and objectives
	(s_hs_builtin_signature *)&g_hs_player_invert_look_signature,
	(s_hs_builtin_signature *)&g_hs_is_look_inverted_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_728_signature,
	(s_hs_builtin_signature *)&g_hs_player_selected_level_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_730_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_731_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_732_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_733_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_734_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_735_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_736_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_737_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_738_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_739_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_740_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_741_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_742_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_743_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_744_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_745_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_746_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_747_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_748_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_749_signature,
	(s_hs_builtin_signature *)&g_hs_objectives_reset_signature,
	(s_hs_builtin_signature *)&g_hs_objectives_reveal_through_signature,
	(s_hs_builtin_signature *)&g_hs_objectives_complete_through_signature,
	(s_hs_builtin_signature *)&g_hs_disable_controller_rumble_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_754_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_755_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_756_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_757_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_758_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_759_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_760_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_761_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_762_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_763_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_764_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_765_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_766_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_767_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_768_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_769_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_770_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_771_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_772_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_773_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_774_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_775_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_776_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_777_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_778_signature,

	// [779 to 835] Credits and sound levels
	(s_hs_builtin_signature *)&g_hs_movie_play_credits_signature,
	(s_hs_builtin_signature *)&g_hs_movie_ticks_remaining_signature,
	(s_hs_builtin_signature *)&g_hs_discard_real_signature,
	(s_hs_builtin_signature *)&g_hs_sound_mixbin_headroom_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_783_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_784_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_785_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_786_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_787_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_788_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_789_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_790_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_791_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_792_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_793_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_794_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_795_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_796_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_797_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_798_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_799_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_800_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_801_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_802_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_803_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_804_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_805_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_806_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_807_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_808_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_809_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_810_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_811_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_812_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_813_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_814_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_815_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_816_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_817_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_818_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_819_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_820_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_821_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_822_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_823_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_824_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_825_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_826_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_827_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_828_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_829_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_830_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_831_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_832_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_833_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_834_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_835_signature,

	// [836 to 846] Child objects
	(s_hs_builtin_signature *)&g_hs_object_list_children_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_837_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_838_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_839_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_840_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_841_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_842_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_843_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_844_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_845_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_846_signature,

	// [847 to 868] Scenario interpolators
	(s_hs_builtin_signature *)&g_hs_interpolator_start_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_start_eased_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_stop_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_resume_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_select_for_toggle_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_select_for_toggle_alias,
	(s_hs_builtin_signature *)&g_hs_interpolator_set_value_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_current_value_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_start_value_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_target_value_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_accumulated_input_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_progress_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_start_time_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_end_time_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_convert_value_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_at_fraction_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_at_time_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_after_delay_signature,
	(s_hs_builtin_signature *)&g_hs_interpolators_stop_all_signature,
	(s_hs_builtin_signature *)&g_hs_interpolators_resume_all_signature,
	(s_hs_builtin_signature *)&g_hs_interpolator_toggle_last_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_868_signature,

	// [869 to 888] Weather, attachments, messages, sounds, cutscenes and resources
	(s_hs_builtin_signature *)&g_hs_weather_fade_in_signature,
	(s_hs_builtin_signature *)&g_hs_weather_fade_out_signature,
	(s_hs_builtin_signature *)&g_hs_weather_set_strength_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_872_signature,
	(s_hs_builtin_signature *)&g_hs_attach_player_weapon_signature,
	(s_hs_builtin_signature *)&g_hs_object_reattach_children_signature,
	(s_hs_builtin_signature *)&g_hs_vehicle_enable_spray_signature,
	(s_hs_builtin_signature *)&g_hs_campaign_modifier_enable_signature,
	(s_hs_builtin_signature *)&g_hs_campaign_modifier_is_active_signature,
	(s_hs_builtin_signature *)&g_hs_sound_set_volumes_signature,
	(s_hs_builtin_signature *)&g_hs_sound_reload_effects_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_checkpoint_request_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_revert_check_signature,
	(s_hs_builtin_signature *)&g_hs_sound_cutscene_loop_details_signature,
	(s_hs_builtin_signature *)&g_hs_screen_set_gamma_signature,
	(s_hs_builtin_signature *)&g_hs_model_request_resources_signature,
	(s_hs_builtin_signature *)&g_hs_structure_request_resources_signature,
	(s_hs_builtin_signature *)&g_hs_lightmap_vertex_colors_signature,
	(s_hs_builtin_signature *)&g_hs_bitmap_request_image_signature,
	// hs_return_constant_55 returns a long.
	(s_hs_builtin_signature *)&g_hs_constant_55_signature,

	// [889 to 910] Bloom, resource wait, sound refresh, shadows and animation lookup
	(s_hs_builtin_signature *)&g_hs_bloom_enable_overrides_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_request_reset_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_passes_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_brightness_threshold_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_strength_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_falloff_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_brightness_weight_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_blending_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_discard_destination_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_unused_flag_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_alpha_signature,
	(s_hs_builtin_signature *)&g_hs_bloom_set_alpha_boost_signature,
	(s_hs_builtin_signature *)&g_hs_resources_request_wait_signature,
	(s_hs_builtin_signature *)&g_hs_sound_skip_refresh_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_903_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_904_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_905_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_disable_shadows_signature,
	(s_hs_builtin_signature *)&g_hs_cutscene_enable_shadows_signature,
	(s_hs_builtin_signature *)&g_hs_animation_lookup_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_909_signature,
	(s_hs_builtin_signature *)&g_hs_no_operation_910_signature,
};

/* hs_cast_table_initialize fills the table by requested type (row) and source type (column). */
t_hs_type_cast_proc g_hs_type_cast_table[k_hs_type_count * k_hs_type_count];

/* Converts the result to the type the caller expects, stores it in the caller's result slot
   and pops the call frame. A passthrough function forwards its result without conversion. */
// @retail 0x209ae0
void hs_thread_return_value(long thread_index, long value)
{
	long absolute_index = thread_index & k_record_pool_index_mask;
	s_hs_thread *thread = &((s_hs_thread *)g_hs_threads->data)[absolute_index];
	short returned_type;
	s_hs_expression_node *node =
		&((s_hs_expression_node *)g_hs_expression_nodes->data)[thread->frame->expression_node_index & k_record_pool_index_mask];
	short wanted_type;

	// The callee declares the result type. The call site supplies the type it needs.
	if (!(node->flags & _hs_expression_node_flag_script_call))
		returned_type = g_hs_functions_table[node->function_index]->return_type;
	else
		returned_type = g_scenario->scripts[node->script_index].return_type;
	wanted_type = node->type;

	// A built-in function can leave the upper bytes of a short or a bool unset. The console passes them on.
	PORT_SET_IF(!(node->flags & _hs_expression_node_flag_script_call), value, hs_returned_value_widen(returned_type, value));

	if (returned_type != wanted_type && returned_type != _hs_type_passthrough)
	{
		/* A name remains a scenario index until the caller requests an object. The repeated conversion
		   branches match the original's code. The cast table handles object lists, including lists made
		   from a single name. */
		if (wanted_type < _hs_type_object_name)
		{
			if (wanted_type >= _hs_type_object && wanted_type <= _hs_type_scenery)
			{
				if (returned_type >= _hs_type_object_name && returned_type <= _hs_type_scenery_name)
					value = object_from_scenario_name((short)value);
			}
			else
			{
				value = g_hs_type_cast_table[wanted_type * k_hs_type_count + returned_type](value);
			}
		}
		// No declared type follows _hs_type_scenery_name. Keep the original upper branch.
		else if (wanted_type > _hs_type_scenery_name)
		{
			if (wanted_type >= _hs_type_object && wanted_type <= _hs_type_scenery)
			{
				if (returned_type >= _hs_type_object_name && returned_type <= _hs_type_scenery_name)
					value = object_from_scenario_name((short)value);
			}
			else
			{
				value = g_hs_type_cast_table[wanted_type * k_hs_type_count + returned_type](value);
			}
		}
	}

	// hs_thread_evaluate_expression saved the destination in the caller before pushing this frame.
	*thread->frame->next->result = value;
	// Reload the thread after writing through the caller's result pointer.
	thread = &((s_hs_thread *)g_hs_threads->data)[absolute_index];
	thread->frame = thread->frame->next;
}

// Discards the current call frame without returning a value.
// @retail 0x209c60
void hs_thread_frame_pop(long thread_index)
{
	s_hs_thread *thread = &((s_hs_thread *)g_hs_threads->data)[thread_index & k_record_pool_index_mask];
	thread->frame = thread->frame->next;
}

/* Wakes an unfinished thread by restoring an overridden wait or clearing its sleep timer.
   The first delay imposed by another thread saves the original wake tick or sleep state.
   A wake restores that value even after the delay expires, so the thread may still have to wait.
   Without an override it also ends a condition wait, a call to built-in function 21 that sleeps
   until a condition is true or an optional timeout expires. The wait can be the top frame
   or the one below it. If both match,
   only the top one ends. The function pops the frames down to and including the wait, which
   leaves the wait's caller on top.
   The test checks only the index. A node keeps function and script indices in the same field,
   so a call to scenario script 21 also matches. */
// @retail 0x209c80
void __stdcall hs_thread_wake(long thread_index)
{
	s_hs_thread *thread = &((s_hs_thread *)g_hs_threads->data)[thread_index & k_record_pool_index_mask];
	if (thread->sleep_until != k_hs_thread_finished)
	{
		thread->sleep_until = k_hs_run_immediately;
		if (thread->flags & _hs_thread_flag_sleep_overridden)
		{
			thread->sleep_until = thread->saved_sleep_until;
			thread->flags &= ~_hs_thread_flag_sleep_overridden;
		}
		else
		{
			s_hs_frame *frame = thread->frame;
			if (frame->expression_node_index != NONE &&
				((s_hs_expression_node *)g_hs_expression_nodes->data)[
					frame->expression_node_index & k_record_pool_index_mask].function_index == k_hs_function_sleep_until_condition)
			{
				hs_thread_frame_pop(thread_index);
			}
			else
			{
				// The wait may have pushed a call to evaluate its interval, timeout or condition.
				frame = frame->next;
				if (frame && frame->expression_node_index != NONE &&
					((s_hs_expression_node *)g_hs_expression_nodes->data)[
						frame->expression_node_index & k_record_pool_index_mask].function_index == k_hs_function_sleep_until_condition)
				{
					hs_thread_frame_pop(thread_index);
					hs_thread_frame_pop(thread_index);
					// A pending first visit belongs to the discarded child. The wait's caller must resume.
					thread->flags &= ~_hs_thread_flag_initialize;
				}
			}
		}
	}
}
