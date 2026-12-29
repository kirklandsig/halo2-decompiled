/* The types, values and function signatures of the script interpreter. The prefix hs marks the names
   of this script system. Its threads and expression nodes are in hs_scheduler.h.
   The interpreter uses type numbers to read values and convert arguments and results.
   Each built-in function has a signature that identifies its evaluator, the routine that runs it. */

#ifndef HS_H
#define HS_H

#include "base_definitions.h"

enum
{
	k_maximum_hs_function_parameters = 8,
	k_hs_signature_with_usage = 2
};

/* These numbers identify types in compiled expressions and index both axes of g_hs_type_cast_table. */
enum e_hs_type
{
	_hs_type_unparsed = 0,
	_hs_type_special_form,
	_hs_type_function_name,
	_hs_type_passthrough,
	_hs_type_void,
	_hs_type_boolean,
	_hs_type_real,
	_hs_type_short_integer,
	_hs_type_long_integer,
	_hs_type_string,
	_hs_type_script,
	_hs_type_string_id,
	_hs_type_unit_seat_mapping,
	_hs_type_trigger_volume,
	_hs_type_cutscene_flag,
	_hs_type_cutscene_camera_point,
	_hs_type_cutscene_title,
	_hs_type_cutscene_recording,
	_hs_type_device_group,
	_hs_type_ai,
	_hs_type_ai_command_list,
	_hs_type_ai_command_script,
	_hs_type_ai_behavior,
	_hs_type_ai_orders,
	_hs_type_starting_profile,
	_hs_type_conversation,
	_hs_type_structure_bsp,
	_hs_type_navpoint,
	_hs_type_point_reference,
	_hs_type_style,
	_hs_type_hud_message,
	_hs_type_object_list,
	_hs_type_sound,
	_hs_type_effect,
	_hs_type_damage,
	_hs_type_looping_sound,
	_hs_type_animation_graph,
	_hs_type_damage_effect,
	_hs_type_object_definition,
	_hs_type_bitmap,
	_hs_type_shader,
	_hs_type_render_model,
	_hs_type_structure_definition,
	_hs_type_lightmap_definition,
	_hs_type_game_difficulty,
	_hs_type_team,
	_hs_type_actor_type,
	_hs_type_hud_corner,
	_hs_type_model_state,
	_hs_type_network_event,
	_hs_type_object,
	_hs_type_unit,
	_hs_type_vehicle,
	_hs_type_weapon,
	_hs_type_device,
	_hs_type_scenery,
	_hs_type_object_name,
	_hs_type_unit_name,
	_hs_type_vehicle_name,
	_hs_type_weapon_name,
	_hs_type_device_name,
	_hs_type_scenery_name
};

/* The interpreter passes each value in one 32-bit slot. Booleans use the low byte and shorts
   the low half. A string occupies the slot as a pointer. */
union script_value
{
	dword bits;
	real real_value;
	long long_integer;
	short short_integer;
	word word_value;
	byte byte_value;
	bool boolean;
	char const *string;
};

/* An evaluator runs one call of a built-in function. It can return before it has a result, for example
   while an argument still needs evaluation. The interpreter then visits it again later.
   When the result is ready, the evaluator passes it to hs_thread_return_value, which ends the call.
   The interpreter sets initialize on the first visit to a call and clears it when the call resumes. */
typedef void (__stdcall *hs_evaluate_proc)(short function_index, long thread_index, bool initialize);

/* Each entry in the function table points to a signature. Only parameter_count types belong to
   the entry. A special form chooses which arguments to evaluate and when. For example,
   a conditional evaluates its test and then only the selected branch. The evaluator handles
   the arguments itself, so a usage string can take the place of a fixed list of types. */
struct s_hs_builtin_signature
{
	short return_type; /* A passthrough result goes to the caller without a cast. */
	/* k_hs_signature_with_usage, k_hs_yields_to_command_script_flag (hs_game_evaluators.cpp, for the orders of
	   command scripts) or zero. Nothing in src/ reads the flags. */
	word flags;
	hs_evaluate_proc evaluate;
	void const *usage_string; /* Argument syntax for k_hs_signature_with_usage, otherwise NULL. */
	short parameter_count;
	short parameter_types[k_maximum_hs_function_parameters];
};

/* The table in hs_evaluation.cpp starts with g_hs_sequence_signature at index zero.
   Entry 3, conditional pairs, has a signature but no evaluator. */
extern s_hs_builtin_signature *g_hs_functions_table[];

/* Return the signature for a built-in function index from 0 through 910. The caller checks the index. */
inline s_hs_builtin_signature *hs_lookup_script_function(short function_index)
{
	return g_hs_functions_table[function_index];
}

#endif
