// @flags /O2 /Ob1 /arch:SSE /Gr
/* Game scripts use these built-in functions to read and change game state.
   Helpers for objects, damage, player profiles, strings and weather precede the evaluators.
   A unit is a biped or vehicle. The scenario defines the level's named objects and placements.
   The first evaluator, hs_evaluate_boolean_negation [25], shows how a call returns a result.
   Its signature gives the evaluator, result type and argument types. The argument collector,
   hs_evaluate_frame_collect_parameters, starts at most one argument per visit. When it returns NULL,
   the evaluator waits for another visit. The visit after the last argument returns the array.
   A type mismatch leaves the remaining slots unfilled. Evaluators return void and send
   results to the script through hs_thread_return_value, passing real numbers as raw bits.

   object_get finds an object's record and returns the short view of it in slot_handler.h.
   Where a function needs a field that the view leaves out, it casts the result to a fuller record.

   The subject index in hs_game_evaluators.h follows g_hs_functions_table in hs_evaluation.cpp.
   Brackets give the table index. A heading with several indices covers related calls.
   Compiled scripts call functions by index, so definitions can appear in any order.
   Several earlier entries follow [906, 907], starting with [45].

   The levels' scripts know two players. In the PC version's campaign for three or four, each of these two can have a
   partner, which campaign_script_partner (campaign_players.h) gives. The evaluators that place, turn, hide, stop or
   equip one of the two, take it out of its seat or change its navigation points include the partner. Others, such as
   hs_unit_set_vitality, act on the one unit only. */

#include "location_queries.h"
#include "player_slot_state.h"
#include "object_kinds.h"
#include "game_time_conversion.h"
#include "object_datum.h"
#include "scenario_named_objects.h"
#include "object_tag_definitions.h"
#include "object_function_lookup.h"
#include "player_datum.h"
#include "player_lifecycle.h"
#include "player_slots.h"
#include "bitmap_sequences.h"
#include "structure_geometry.h"
#include "breakable_surface_state.h"
#include "camera_scripting_view.h"
#include "sound_gain_curves.h"
#include "layout_checks.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "main_globals.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "game_state_memory.h"
#include "hs_game_evaluators.h"
#include "scripted_lighting.h"
#include "hud_status.h"
#include "render_targets.h"
#include "hud_messages.h"
#include "kill_volumes.h"
#include "unit_recording_playback.h"
#include "unit_record.h"
#include "timed_effect.h"
#include "physics_globals.h"
#include "ai_script_commands.h"
#include "unit_requests.h"
#include "unit_script_functions.h"
#include "scenario_value_interpolation.h"
#include "object_memory_and_update.h"
#include "object_script_values.h"
#include "unit_animation_access.h"
#include "actor_path_movement.h"
#include "command_scripts.h"
#include "command_script_targeting.h"
#include "script_object_list.h"
#include "machine_door_automation.h"
#include "unit_animation_control.h"
#include "model_name_lookup.h"
#include "data_array.h"
#include "object_markers.h"
#include "object_queries.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include "object_regions.h"
#include "animation_graph_lookups.h"
#include <string.h>
#include <math.h>
#include <xmmintrin.h>

#include "game_engine_shared_rules.h"
#include "checkpoint_sequence.h"
#include "hud_message_display.h"
#include "sound_effects_image.h"
#include "object_value_fades.h"
#include "record_pool.h"
#include "object_placement_flags.h"
#include "devices.h"
#include "camera_lifecycle.h"
#include "actor_unit_management.h"
#include "cutscene_state.h"
#include "timed_effects.h"
#include "input_gamepads.h"
#include "sound_impulse_playback.h"
#include "ai.h"
#include "hs_scheduler.h"
#include "object_deletion.h"
#include "game_state_module_callbacks.h"
#include "looping_sound_tag_lookup.h"
#include "sound_effect_tracks.h"
#include "player_hint_state.h"
#include "bloom_overrides.h"
#include "campaign_players.h"
#include "sound_driver_voices_and_fades.h"
#include "simulation_entity_create.h"
#include "object_base_type.h"
#include "trigger_volumes.h"
#include "object_list_creation.h"
#include "unit_script_queries.h"
#include "resource_requests.h"
#include "structure_location.h"
#include "object_lifecycle.h"
#include "loop_allocator.h"
#include "effect_new_from_impact.h"
#include "effect_instances.h"
#include "damage.h"
#include "damage_event.h"
#include "object_list_storage.h"
#include "object_attachment.h"
#include "object_interpolated_values.h"
#include "object_attachments.h"
#include "object_scripted_changes.h"
#include "object_vitality_floor.h"
#include "bitmap_texture_fetch.h"
#include "texture_cache_bitmaps.h"
#include "object_camera.h"
#include "render_light_setup.h"
#include "scenery.h"
#include "scenery_animation.h"
#include "unit_animation_layers.h"
#include "unit_rider_list.h"
#include "weapons.h"
#include "unit_object_type.h"
#include "device_position_snap.h"
#include "game_allegiances.h"
#include "squad_management.h"
#include "ai_actor_removal.h"
#include "ai_squad_relocation.h"
#include "vehicle_overturn_test.h"
#include "scenario_flocks.h"
#include "ai_dialogue_playback.h"
#include "ai_triggers_and_scenes.h"
#include "object_looping_sound_playback.h"
#include "camera_modes.h"
#include "cutscene_camera_motion.h"
#include "game_loop.h"
#include "player_control_view.h"
#include "camera_effects.h"
#include "game_time.h"
#include "sound_playback.h"
#include "sound_script_playback.h"
#include "vehicles.h"
#include "hud_scripted_waypoints.h"
#include "mission_objectives.h"
#include "user_interface_attract_mode.h"
#include "movie_player.h"
#include "object_children_list.h"
#include "lightmap_color_request.h"
#include "main_requests.h"
#include "looping_sound_preload.h"
#include "timed_effect_values.h"
#include "sound_driver_channels.h"
#include "cutscene_points.h"
#include "value_limits.h"
#include "port_differences.h"
#include "random_fraction.h"

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#define DEGREES_TO_RADIANS (3.14159265358979323846f / 180.0f)

#define k_minimum_weather_fade_seconds 0.0001f
#define k_default_gravity 4.1712594f
#define k_default_channel_blend_seconds 1.0f
#define k_default_command_wait_scale 1.0f
#define k_default_command_sound_scale 1.0f
#define k_default_arrival_radius 0.0f
#define k_default_pass_through_speed 0.0f
#define k_no_title_delay_seconds 0.0f
#define k_default_frame_fade_exponent 1.0f
#define k_default_water_density 1.0f
#define k_default_air_density 0.0011f
#define k_maximum_ground_adhesion_delay_seconds 5.0f
#define k_maximum_screen_gamma 5.0f
#define k_ai_type_high_bits 0xc0000000

enum
{
	k_hs_yields_to_command_script_flag = 1,
	k_no_required_object_header_flags = 0,
	k_first_animation_frame = 0,
	k_script_sound_default_label = 0,
	k_no_duration_address = 0,
	k_animation_end_margin_ticks = 2,
	k_maximum_temporary_shield_stun_ticks = 0x7ffe,
	k_permanent_shield_stun_ticks = 0x7fff
};

// Bits that scripts set or clear, grouped by the word that holds them.
enum
{
	// rigid_body_flags in s_object_common_datum
	_object_skip_physics_on_detach_bit = 7,
	k_rigid_body_phantom_minimum_power_bit = 10, // machine_object_type.cpp reads it by the same name
	// vitality_flags_word in s_object_common_datum
	_object_cannot_die_bit = 14,
	// machine_flags in s_script_device
	_machine_one_sided_bit = 2,
	_machine_override_lock_bit = 4
};

enum
{
	k_recorded_animation_no_end_action = 0,
	k_recorded_animation_finished_flag = 1,
	k_recorded_animation_stopped_by_script_flag = 2,
	k_recorded_animation_delete_unit_flag = 8,
	k_recorded_animation_fix_vehicle_motion_flag = 0x10
};

// The action history and the input locks use the same direction bits.
enum
{
	_script_look_up_bit = 10,
	_script_look_down_bit = 11,
	_script_turn_left_bit = 12,
	_script_turn_right_bit = 13,
	_script_move_forward_bit = 14,
	_script_move_backward_bit = 15,
	_script_move_left_bit = 16,
	_script_move_right_bit = 17,
	_script_force_look_up_bit = 21,
	_script_force_look_down_bit = 22,
	k_script_look_mask = FLAG(_script_look_up_bit) | FLAG(_script_look_down_bit) |
		FLAG(_script_turn_left_bit) | FLAG(_script_turn_right_bit),
	k_script_movement_mask = FLAG(_script_move_forward_bit) | FLAG(_script_move_backward_bit) |
		FLAG(_script_move_left_bit) | FLAG(_script_move_right_bit),
	_player_look_disabled_bit = 0
};

// Scripts test the entry restriction and set the lethal hit directly in the unit's state flags.
struct s_script_unit_flags
{
	byte unknown000[offsetof(s_unit_record, state_flags)];
	dword : 12;
	dword blocks_player_entry : 1;
	dword : 14;
	dword hit_on_lethal_region : 1;
	dword : 4;
};

CHECK_SIZE(s_script_unit_flags, offsetof(s_unit_record, team));
CHECK_OFFSET(s_animated_unit, control_offset, 0x33e);

// A machine stores its lock and one-sided flags after the common device record.
struct s_script_device
{
	byte unknown000[0x134];
	real power;
	byte unknown138[0x140 - 0x138];
	real position;
	byte unknown144[0x1cc - 0x144];
	dword machine_flags;
};

CHECK_OFFSET(s_script_device, power, 0x134);
CHECK_OFFSET(s_script_device, position, 0x140);
CHECK_OFFSET(s_script_device, machine_flags, 0x1cc);

s_record_pool *g_object_list_headers;

/* The view of s_timed_effect_globals that hs_effect_begin uses to clear all current parameters at once.
   It writes is_enabled as a bool, while the renderer reads it as a byte. */
struct s_timed_effect_view
{
	byte current_parameters[offsetof(s_timed_effect_globals, is_enabled)];
	bool is_enabled;
	bool is_initialized;
};

CHECK_OFFSET(s_timed_effect_view, is_enabled, offsetof(s_timed_effect_globals, is_enabled));
CHECK_OFFSET(s_timed_effect_view, is_initialized, offsetof(s_timed_effect_globals, is_initialized));

byte g_hs_paired_flags_first;
byte g_hs_paired_flags_second;

s_bloom_overrides *g_bloom_overrides;

// Sets when the script thread can run again.
// A command script gives orders to an actor, the AI controlling a unit.
// The actor resumes the script through hs_thread_run_if_due.
inline void hs_thread_set_sleep(long thread_index, long sleep_until)
{
	((s_hs_thread *)g_hs_threads->data)[thread_index & k_record_pool_index_mask].sleep_until = sleep_until;
}

/* Passes a real result to the script through the call frame as its raw bits. */
inline void hs_return_real(long thread_index, real value)
{
	hs_thread_return_value(thread_index, *(long *)&value);
}

// Converts seconds to game ticks using the current rounding mode.
inline long game_seconds_to_ticks_round(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

byte g_vehicle_ground_spray_enabled;
bool g_campaign_modifiers_active[k_campaign_modifier_message_count + 1];

// The countdown fields of s_hud_state from timer_start_time on.
// hud_timer_ticks_left takes a pointer to that place and reads timer_ticks as a short.
// While paused, timer_ticks gives the time left. Even a repeated pause
// subtracts elapsed ticks from a positive count.
struct s_hud_timer_view
{
	long timer_start_time;
	short timer_ticks;
	short secondary_ticks;
	short offset_x;
	short offset_y;
	short timer_corner;
	bool is_timer_paused;
	bool is_timer_enabled;
};

CHECK_LAYOUT(offsetof(s_hud_state, timer_start_time) + sizeof(s_hud_timer_view) == sizeof(s_hud_state));

s_light_globals *g_light_globals;

// The object camera's settings, which the renderer shares, as plain longs (see hs_game_evaluators.h).
long g_object_camera[k_object_camera_long_count];
byte g_object_camera_replaces_view;
long *g_mission_objective_states;
byte g_cutscene_object_shadows_enabled;
long g_command_script_current_actor_index;

point3f g_screen_fade_color;

// The block that the two tracks in sound_effect_tracks.cpp share. Damage uses the first 0x14 bytes.
// Scripts can scale the second track by matching its active label or replace it with another known effect.
struct s_script_sound_track_view
{
	byte damage_track[0x14];
	bool is_script_track_active;
	byte unknown15[0x20 - 0x15];
	long script_label;
	real script_scale;
};
CHECK_OFFSET(s_script_sound_track_view, is_script_track_active, 0x14);
CHECK_OFFSET(s_script_sound_track_view, script_label, 0x20);
CHECK_OFFSET(s_script_sound_track_view, script_scale, 0x24);

s_new_hud_globals *g_new_hud_state;

// Script command 622 reads the field right after the shared vehicle record.
// s_vehicle in vehicles.cpp describes the rest of the vehicle.
struct s_script_vehicle
{
	byte unknown000[sizeof(s_vehicle_record)];
	long script_query_value;
};

CHECK_OFFSET(s_script_vehicle, script_query_value, 0x3ac);

typedef void (__stdcall *hs_object_name_callback)(short name_index);

// Tries to create the object at its scenario placement if the name is free.
// @retail 0x29fd40
void __stdcall object_create_for_name(short name_index)
{
	if (name_index != NONE)
		object_create_by_scenario_name(name_index, false);
}

// Tries to create another instance at the named scenario placement.
// The old object stays in play under a new identifier and loses the name
// even if creation fails.
// @retail 0x29fd60
void __stdcall object_force_named_creation(short name_index)
{
	if (name_index != NONE)
		object_create_by_scenario_name(name_index, true);
}

// Requests deletion of the named object before trying to replace it.
// An object tied to a player survives and keeps the name, blocking replacement.
// @retail 0x29fd80
void __stdcall object_recreate_by_name(short name_index)
{
	if (name_index != NONE)
	{
		long object_index = object_from_scenario_name(name_index);
		if (object_index != NONE && !object_is_tied_to_player(object_index))
			object_request_deletion(object_index);
		object_create_by_scenario_name(name_index, false);
	}
}

// Requests deletion of the named object unless it is tied to a player.
// @retail 0x29fdd0
void __stdcall object_delete_by_name(short name_index)
{
	if (name_index != NONE)
	{
		long object_index = object_from_scenario_name(name_index);
		if (object_index != NONE && !object_is_tied_to_player(object_index))
			object_request_deletion(object_index);
	}
}

/* Computes the distance between two points in three dimensions.
   This is the inline form of distance3d. The order of the terms matches the original's code. */
inline real distance3d_inline(point3f const *from, point3f const *to)
{
	vector3f delta;
	delta.i = to->x - from->x;
	delta.j = to->y - from->y;
	delta.k = to->z - from->z;
	return (real)sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k));
}

/* Returns true when every listed object's center lies inside the volume if all is true,
   or when at least one center lies inside if all is false.
   A trigger volume is a region of the level that scripts can test for entry.
   An empty list passes the test for all and fails the test for any.
   The repeated checks for NONE match the original's code. */
// @retail 0x29f6c0
bool trigger_volume_has_listed_objects(long list_index, short trigger_volume_index, bool all)
{
	bool result = all;
	long reference_index;
	long object_index = object_list_begin_walk_inlined(list_index, &reference_index);
	if (object_index == NONE)
		goto done;
	while (object_index != NONE)
	{
		point3f const *center = object_index == NONE ? NULL :
			&object_get(object_index)->bounds_center;
		if (trigger_volume_contains_point(trigger_volume_index, center))
		{
			if (!all)
			{
				result = true;
				break;
			}
		}
		else if (all)
		{
			result = false;
			break;
		}
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
done:
	return result;
}

/* Adds a player's unit to the front of the list. Each reference links one unit into the list.
   The list count still increases if the reference pool is full. */
inline void object_list_prepend_player_unit(long list_index, long object_index)
{
	s_script_object_list *list = &((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask];
	long reference_index = record_pool_allocate(g_object_list_references);
	if (reference_index != NONE)
	{
		s_script_object_reference *reference = (s_script_object_reference *)(g_object_list_references->data +
			(reference_index & k_record_pool_index_mask) * g_object_list_references->size);
		reference->object_index = object_index;
		reference->next_reference_index = list->first_reference_index;
		list->first_reference_index = reference_index;
	}
	list->count++;
}

// Lists players' units in reverse player order, skipping players without units.
// With three or four campaign players, the two script slots come first, slot 1 before slot 0.
// Slot 0 prefers player 1 over 3 and slot 1 prefers
// player 2 over 4. A full pair supplies both slots if the other pair has no units.
// @retail 0x29f480
long object_list_from_players(void)
{
	long list_index = object_list_create();
	// If allocation fails, the port returns NONE. For each player with a unit, the console
	// writes to list 65535, far out of bounds.
	PORT_RETURN_IF(list_index == NONE || campaign_list_player_units(list_index), list_index);
	s_record_pool *players = g_player_records;
	long player_index = data_datum_index(players, record_pool_get_next_used_index(players, 0));
	while (player_index != NONE)
	{
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask];
		if (player->unit_index != NONE)
			object_list_prepend_player_unit(list_index, player->unit_index);
		players = g_player_records;
		player_index = data_datum_index(players, data_find_index(players,
			player_index == NONE ? 0 : (player_index & k_record_pool_index_mask) + 1));
	}
	return list_index;
}

/* Tests whether the object's bounds center lies inside the trigger volume.
   The pointer arithmetic for the bounds center matches the original's code.
   It gives &object_get(object_index)->bounds_center. */
PRIVATE __forceinline bool object_is_inside_volume(long object_index, short trigger_volume_index)
{
	s_object_common_datum *object_data = (s_object_common_datum *)object_get(object_index);
	object_data = (s_object_common_datum *)((byte *)object_data + (long)offsetof(s_object_common_datum, bounds_center));
	return trigger_volume_contains_point(trigger_volume_index, (point3f const *)object_data);
}

/* Tries to move players whose units' bounds centers are outside or on the volume boundary.
   A volume whose object or node is missing contains nobody.
   A valid cutscene flag gives the destination and facing. Even a failed move turns the unit.
   If no spot is available for a player's biped, the game reserves it for respawn. */
// @retail 0x29f5b0
void players_teleport_outside_volume(short trigger_volume_index, short cutscene_flag_index)
{
	s_record_pool *players = g_player_records;
	long player_index = data_datum_index(players, record_pool_get_next_used_index(players, 0));
	while (player_index != NONE)
	{
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask];
		if (player->unit_index != NONE &&
			!object_is_inside_volume(player->unit_index, trigger_volume_index))
		{
			hs_object_apply_cutscene_flag(player->unit_index, cutscene_flag_index, true, true);
		}
		players = g_player_records;
		player_index = data_datum_index(players, data_find_index(players,
			player_index == NONE ? 0 : (player_index & k_record_pool_index_mask) + 1));
	}
}

/* Returns the distance to the nearest object in the list, or -1 for a missing target or an empty list. */
// @retail 0x29fad0
real objects_distance_to_object(long list_index, long object_index)
{
	real minimum_distance = k_real_max;
	if (object_index != NONE)
	{
		point3f origin;
		object_get_world_position(object_index, &origin);
		long reference_index;
		long list_object_index = object_list_begin_walk(list_index, &reference_index);
		while (list_object_index != NONE)
		{
			point3f point;
			object_get_world_position(list_object_index, &point);
			real distance = distance3d_inline(&origin, &point);
			if (minimum_distance > distance)
				minimum_distance = distance;
			list_object_index = object_list_advance_reference_inlined(&reference_index);
		}
	}
	if (minimum_distance == k_real_max)
		return -1.0f;
	return minimum_distance;
}

/* Tests whether the unit looks toward the target within a strict angle limit in degrees,
   ignoring obstacles. The target point is a unit's head marker or first node, otherwise
   the object's bounds center. Vectors shorter than 0.0001 stay unscaled. NONE gives false. */
// @retail 0x29f7a0
bool unit_can_see_object(long object_index, long unit_index, real degrees)
{
	bool result = false;
	if (object_index != NONE)
	{
		point3f point;
		if (object_try_get(object_index, k_object_unit_mask))
		{
			s_object_marker marker;
			object_find_markers(object_index, _marker_head, &marker, 1, false);
			point = marker.matrix.position;
		}
		else
		{
			point = object_get(object_index)->bounds_center;
		}
		result = unit_is_facing_point(unit_index, &point, degrees * DEGREES_TO_RADIANS);
	}
	return result;
}

/* Returns true if any listed unit faces the object within the strict angle limit in degrees.
   Obstacles do not matter. NONE for the object or an empty list gives false.
   The two facing tests keep a volatile result to match the original's code. */
// @retail 0x29f850
bool object_list_can_see_object(long list_index, long object_index, real degrees)
{
	volatile bool result = false;
	long reference_index;
	long unit_index = object_list_begin_walk_inlined(list_index, &reference_index);
	if (unit_index != NONE)
	{
		do
		{
			if (unit_try_and_get(unit_index) && unit_can_see_object(object_index, unit_index, degrees))
				return true;
			unit_index = object_list_advance_reference_inlined(&reference_index);
		} while (unit_index != NONE);
		return result;
	}
	return result;
}

/* Returns true if any listed unit faces the flag within the strict angle limit in degrees.
   Obstacles do not matter. An invalid flag or an empty list gives false. */
// @retail 0x29f970
bool object_list_can_see_flag(long list_index, short cutscene_flag_index, real degrees)
{
	volatile bool result = false;
	long reference_index;
	long unit_index = object_list_begin_walk_inlined(list_index, &reference_index);
	if (unit_index != NONE)
	{
		do
		{
			if (unit_try_and_get(unit_index) &&
				cutscene_flag_index >= 0 &&
				cutscene_flag_index < g_scenario->cutscene_flag_count &&
				unit_is_facing_point(unit_index,
					&g_scenario->cutscene_flags[cutscene_flag_index].position,
					degrees * DEGREES_TO_RADIANS))
			{
				return true;
			}
			unit_index = object_list_advance_reference_inlined(&reference_index);
		} while (unit_index != NONE);
		return result;
	}
	return result;
}

/* Returns the nearest listed object's distance from the flag, or -1 for an invalid flag or empty list. */
// @retail 0x29fc00
real objects_distance_to_flag(long list_index, short cutscene_flag_index)
{
	real minimum_distance = k_real_max;
	if (cutscene_flag_index >= 0 &&
		cutscene_flag_index < g_scenario->cutscene_flag_count)
	{
		point3f *position = &g_scenario->cutscene_flags[cutscene_flag_index].position;
		long reference_index;
		long list_object_index = object_list_begin_walk(list_index, &reference_index);
		while (list_object_index != NONE)
		{
			point3f point;
			object_get_world_position(list_object_index, &point);
			real distance = distance3d_inline(position, &point);
			if (minimum_distance > distance)
				minimum_distance = distance;
			list_object_index = object_list_advance_reference_inlined(&reference_index);
		}
	}
	if (minimum_distance == k_real_max)
		return -1.0f;
	return minimum_distance;
}

/* Passes the index of each name containing the text to the callback. Matching is case sensitive. */
// @retail 0x29ff60
void scenario_visit_object_names(char const *substring, hs_object_name_callback callback)
{
	s_scenario_name_table *scenario = (s_scenario_name_table *)g_scenario;
	for (short name_index = 0; name_index < scenario->object_name_count; name_index++)
	{
		s_scenario_object_name *object_name = &scenario->object_names[name_index];
		if (strstr(object_name->name, substring))
			callback(name_index);
	}
}

/* Returns the object at the given position in the list.
   Index zero and negative indices select the first object. An index past the end gives NONE. */
// @retail 0x2a0280
long object_list_get_element(long list_index, short index)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (index > 0 && object_index != NONE)
	{
		object_index = object_list_advance_reference_inlined(&reference_index);
		index--;
	}
	return object_index;
}

// Replaces any shield recharge delay with the given seconds rounded to 0 through 32766 ticks.
// The limit stays below k_permanent_shield_stun_ticks, which suspends recharge indefinitely.
// @retail 0x2a0310
void object_delay_shield_recharge(long object_index, real seconds)
{
	if (object_index != NONE)
	{
		long ticks = game_seconds_to_ticks_round(seconds);
		s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
		object->shield_stun_ticks = (short)PIN(ticks, 0, k_maximum_temporary_shield_stun_ticks);
	}
}

/* Requests a damage state for the named model region, even if it reverses damage.
   A missing model or state leaves the region unchanged. */
// @retail 0x2a0380
void object_set_named_region_state(long object_index, long region_name, short state)
{
	if (object_index != NONE)
	{
		s_slot_object_view *object = object_get(object_index);
		s_object_definition *definition =
			(s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
		// An empty or unknown name gives NONE, which requests the change for every region.
		if (definition->model_tag_index != NONE)
			object_region_change_damage_state(object_index,
				model_find_region(definition->model_tag_index, (string_handle)region_name), state, true);
	}
}

/* Requests resources for listed objects and their descendants. True skips bitmaps
   and limits each model part variant to its first detail level. Sounds get a cache check only.
   The separate calls match the original's code. */
// @retail 0x2a03d0
void object_list_request_resources(long list_index, bool skip_bitmaps)
{
	long reference_index;
	long object_index = object_list_begin_walk(list_index, &reference_index);
	while (object_index != NONE)
	{
		if (skip_bitmaps)
			object_request_resources(object_index, true);
		else
			object_request_resources(object_index, false);
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

/* Requests resources for the cluster (level region) containing the point. It skips bitmaps,
   uses the first detail level per model part variant and only checks the sound cache. */
// @retail 0x2a0470
void cluster_request_resources_at_point(real world_x, real world_y, real world_z)
{
	point3f point;
	s_location location;
	s_structure_bsp_tag *bsp = g_loaded_level_section;

	point.x = world_x;
	point.y = world_y;
	point.z = world_z;
	location_find_for_position(&location, &point);
	if (location.cluster_index >= 0 && location.cluster_index < bsp->cluster_count)
		predicted_resources_request(&bsp->clusters[location.cluster_index].expected_resources,
			_predicted_resources_without_bitmaps);
}

/* Requests deletion of all objects that use the definition, then checks for garbage
   collection and requests memory compaction if enabled. */
// @retail 0x2a0580
void objects_purge_tag_instances(long definition_index)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, k_object_iterator_all_types, k_no_required_object_header_flags);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		if (state.object->definition_index == definition_index)
			object_request_deletion(state.iterator.object_index);
	}
	objects_collect_garbage();
	loop_compact(g_object_memory);
}

/* Starts an impact effect at the flag with an upward surface normal.
   The flag's facing gives both the incoming and fallback directions.
   The extra reference to the position matches the original's code. */
// @retail 0x2a05f0
void effect_create_at_flag(long effect_index, short cutscene_flag_index)
{
	s_cutscene_flag *cutscene_flag =
		&g_scenario->cutscene_flags[cutscene_flag_index];
	point3f *position = &cutscene_flag->position;
	point3f *const &position_reference = position;
	vector3f forward;
	forward.i = cosf(cutscene_flag->yaw) * cosf(cutscene_flag->pitch);
	forward.j = sinf(cutscene_flag->yaw) * cosf(cutscene_flag->pitch);
	forward.k = sinf(cutscene_flag->pitch);
	effect_new_from_impact(position_reference, &forward, g_real_math_up3d, effect_index,
		_impact_effect_mode_with_fallback, _effect_mode_force_creation);
}

/* Starts an effect at a marker on the object, its parent or its holder.
   Only a zero name allows fallback to the object's first node. */
// @retail 0x2a0650
void effect_create_at_marker(long effect_index, long object_index, long marker_name)
{
	if (effect_index != NONE && object_index != NONE)
	{
		s_object_marker marker;
		if (object_find_markers(object_index, marker_name, &marker, 1, false))
			effect_start_at_named_marker(NULL, object_index, marker_name, 1.0f, effect_index, NONE, 1.0f, NULL, NULL);
	}
}

/* Applies damage in a radius around the flag. A distributed client leaves damage to the host.
   Scripted damage uses the same point for the source and the hit.
   The material index in each new damage event starts at NONE. */
// @retail 0x2a06a0
void damage_at_cutscene_flag(short cutscene_flag_index, long definition_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		// Keep the reference to the flag pointer for the original stack layout.
		s_cutscene_flag *const &cutscene_flag =
			&g_scenario->cutscene_flags[cutscene_flag_index];
		s_damage_event damage;
		damage_event_initialize(&damage, definition_index);
		point3f *position = &cutscene_flag->position;
		damage.origin = *position;
		damage.position = damage.origin;
		location_find_for_position(&damage.location, position);
		damage_apply_in_radius(&damage, NONE);
	}
}

/* Places the hit at the object's world position without singling out a node or damage region.
   A distributed client leaves damage to the host. */
// @retail 0x2a07c0
void damage_apply_scripted_hit(long definition_index, long object_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client && object_index != NONE)
	{
		s_damage_event damage;
		damage_event_initialize(&damage, definition_index);
		object_get_world_position(object_index, &damage.position);
		damage.origin = damage.position;
		location_find_for_position(&damage.location, &damage.position);
		damage_apply_to_object(&damage, object_index, NONE, NONE, NONE, NULL);
	}
}

/* Applies a separate hit to each listed object, using its own position as the origin.
   A distributed client leaves damage to the host. */
// @retail 0x2a0730
void damage_apply_to_list(long definition_index, long list_index)
{
	long reference_index;
	long object_index = object_list_begin_walk_inlined(list_index, &reference_index);
	while (object_index != NONE)
	{
		damage_apply_scripted_hit(definition_index, object_index);
		object_index = object_list_advance_reference_inlined(&reference_index);
	}
}

// Returns the first assigned local player slot or NONE if all slots are empty.
// The separate first and next searches keep the original loop in damage_local_player_units.
static inline long local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < k_local_player_limit; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Returns the next assigned local player slot after the index or NONE at the end.
// An index of NONE starts from the first slot.
static inline long local_player_next(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < k_local_player_limit; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Tests whether a player is assigned to the slot. The index must be a slot number or NONE, which gives false.
static inline bool local_player_slot_is_assigned(long local_player_index)
{
	bool result = false;
	if (local_player_index != NONE)
		result = g_local_player_assignments->players_by_user[local_player_index] != NONE;
	return result;
}

/* Applies a separate hit at each local player's unit position. Local players without a unit
   are skipped. A distributed client leaves damage to the host. */
// @retail 0x2a0840
void damage_local_player_units(long definition_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		for (long local_player_index = local_player_first_index();
			local_player_index != NONE;
			local_player_index = local_player_next(local_player_index))
		{
			if (local_player_slot_is_assigned(local_player_index))
			{
				long player_index = g_local_player_assignments->players_by_user[local_player_index];
				long unit_index = ((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask].unit_index;
				if (unit_index != NONE)
				{
					s_damage_event damage;
					damage_event_initialize(&damage, definition_index);
					object_get_world_position(unit_index, &damage.position);
					damage.origin = damage.position;
					location_find_for_position(&damage.location, &damage.position);
					damage_apply_to_object(&damage, unit_index, NONE, NONE, NONE, NULL);
				}
			}
		}
	}
}

// These views of s_player_slot_view read only the low byte of the slot flags.
// The __int64 member aligns the copy of the profile to eight bytes.
struct s_hs_player_profile_view
{
	__int64 unknown000;
	byte unknown008[offsetof(s_player_profile, last_campaign_level) - sizeof(__int64)];
	long last_campaign_level;
	byte unknown060[sizeof(s_player_profile) - offsetof(s_player_profile, last_campaign_level) - sizeof(long)];
};

struct s_hs_player_slot_view
{
	byte flags;
	byte unknown001[offsetof(s_player_slot_view, profile) - sizeof(byte)];
	s_hs_player_profile_view profile;
	long profile_index;
};

CHECK_SIZE(s_hs_player_profile_view, sizeof(s_player_profile));
CHECK_OFFSET(s_hs_player_slot_view, profile, offsetof(s_player_slot_view, profile));
CHECK_OFFSET(s_hs_player_slot_view, profile_index, offsetof(s_player_slot_view, profile_index));

static inline s_hs_player_slot_view *player_slot_get(long index)
{
	return index != NONE ? (s_hs_player_slot_view *)&g_player_slots[index] : NULL;
}

// Returns the current profile's last campaign map ID, even if NONE.
// Pass a valid slot index or NONE. NONE, a signed-out player or a missing file index gives 1.
// @retail 0x2a0960
long player_slot_get_selected_level(short index)
{
	long result = k_default_campaign_level;
	s_hs_player_slot_view *slot = player_slot_get(index);
	if (slot && (slot->flags & _player_slot_flag_signed_in))
	{
		// The profile is copied before its saved index is checked to match the original's code.
		s_hs_player_profile_view profile = slot->profile;
		if (slot->profile_index != NONE)
			result = profile.last_campaign_level;
	}
	return result;
}

/* Resolves source offsets to pointers into the scenario's string data for every string-typed node,
   including global references and calls. */
// @retail 0x2a09c0
void hs_bind_string_nodes(void)
{
	s_record_pool *nodes = g_hs_expression_nodes;
	long string_data = g_scenario->script_literal_data;
	long node_index = data_datum_index(nodes, record_pool_get_next_used_index(nodes, 0));
	while (node_index != NONE)
	{
		s_hs_expression_node *node =
			(s_hs_expression_node *)g_hs_expression_nodes->data + (node_index & k_record_pool_index_mask);
		if (node->type == _hs_type_string)
			node->value = node->source_offset + string_data;
		long next_index = node_index == NONE ? 0 : (node_index & k_record_pool_index_mask) + 1;
		node_index = data_datum_index(nodes, data_find_index(nodes, next_index));
	}
}

long g_weather_stopped;
long g_weather_fade_mode;
real g_weather_fade_rate;
s_fade_record *g_weather_fade_record;
real g_weather_fade_current = 1.0f;
real g_weather_fade_target = 1.0f;

// Saves the current weather fade in the record, if present, and marks it valid.
inline void weather_store_fade(void)
{
	s_fade_record *record = g_weather_fade_record;
	if (record)
	{
		record->stopped = g_weather_stopped;
		record->current = g_weather_fade_current;
		record->target = g_weather_fade_target;
		record->fade_mode = g_weather_fade_mode;
		record->rate = g_weather_fade_rate;
		record->marker = k_fade_record_marker;
	}
}

// Starts a fade to the stored strength if the weather is off.
// The rate assumes a start at zero and at least 0.0001 seconds.
// @retail 0x2a0aa0
void weather_start_fade_in(real seconds)
{
	if (seconds < k_minimum_weather_fade_seconds)
		seconds = k_minimum_weather_fade_seconds;
	if (g_weather_stopped == _weather_stopped)
	{
		g_weather_fade_mode = _weather_fade_start;
		g_weather_fade_rate = g_weather_fade_target / seconds;
	}
	weather_store_fade();
}

// Fades running weather from its current strength to zero over at least 0.0001 seconds.
// @retail 0x2a0b20
void weather_start_fade_out(real seconds)
{
	if (seconds < k_minimum_weather_fade_seconds)
		seconds = k_minimum_weather_fade_seconds;
	if (g_weather_stopped == _weather_running)
	{
		g_weather_fade_mode = _weather_fade_stop;
		g_weather_fade_rate = (0.0f - g_weather_fade_current) / seconds;
	}
	weather_store_fade();
}

// Sets the weather target between 0 and 1 and fades running weather toward it
// over at least 0.0001 seconds. While weather is off, even a pending fade keeps its rate and mode.
// @retail 0x2a0ba0
void weather_set_fade_target(real seconds, real target)
{
	if (seconds < k_minimum_weather_fade_seconds)
		seconds = k_minimum_weather_fade_seconds;
	if (target > 1.0f)
		target = 1.0f;
	else if (target < 0.0f)
		target = 0.0f;
	g_weather_fade_target = target;
	if (g_weather_stopped != _weather_stopped)
	{
		g_weather_fade_rate = (target - g_weather_fade_current) / seconds;
		g_weather_fade_mode = _weather_fade_to_target;
	}
	weather_store_fade();
}

// [25, 26] Negate a boolean or clamp a real between two bounds.
// @retail 0x2a0c40
void __stdcall hs_evaluate_boolean_negation(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = !arguments[0].boolean;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_boolean_negation_signature =
{
	_hs_type_boolean, 0, hs_evaluate_boolean_negation, NULL, 1,
	{ _hs_type_boolean }
};

inline real real_pin(real value, real lower, real upper)
{
	return value < lower ? lower : (value > upper ? upper : value);
}

// @retail 0x2a0c90
void __stdcall hs_evaluate_real_clamp(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = real_pin(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_real_clamp_signature =
{
	_hs_type_real, 0, hs_evaluate_real_clamp, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

/* [28] Builds a list of player units for the script, including remote players' units.
   Players without units are skipped. */
// @retail 0x2a0d10
void __stdcall hs_evaluate_player_units(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, object_list_from_players());
}

extern s_hs_builtin_signature const g_hs_player_units_signature =
{
	_hs_type_object_list, 0, hs_evaluate_player_units, NULL, 0
};

/* [29, 30] Enable or disable the kill volume associated with a trigger volume.
   The trigger volume supplies the bit index. A set bit disables the kill volume. */
// @retail 0x2a0d30
void __stdcall hs_evaluate_kill_volume_enable(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		kill_volume_clear_disable_flag(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_enable_kill_volume_signature =
{
	_hs_type_void, 0, hs_evaluate_kill_volume_enable, NULL, 1,
	{ _hs_type_trigger_volume }
};

// @retail 0x2a0d70
void __stdcall hs_evaluate_kill_volume_disable(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long trigger_volume_index = arguments[0].short_integer;
		if (trigger_volume_index != NONE)
		{
			s_scenario_trigger_volume *trigger_volume = &g_scenario->trigger_volume_entries[trigger_volume_index];
			if (trigger_volume->kill_volume_index != NONE)
				g_kill_volume_globals->disabled_bits[trigger_volume->kill_volume_index >> k_kill_volume_word_shift] |=
					1 << (trigger_volume->kill_volume_index & k_kill_volume_bit_mask);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_disable_kill_volume_signature =
{
	_hs_type_void, 0, hs_evaluate_kill_volume_disable, NULL, 1,
	{ _hs_type_trigger_volume }
};

/* [31] Tries to teleport players near the cutscene flag. Players inside the trigger volume stay put. */
// @retail 0x2a0df0
void __stdcall hs_players_teleport_outside_volume(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		players_teleport_outside_volume(arguments[0].short_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_teleport_outside_players_signature =
{
	_hs_type_void, 0, hs_players_teleport_outside_volume, NULL, 2,
	{ _hs_type_trigger_volume, _hs_type_cutscene_flag }
};

/* [32-34] Test whether one object's center, any listed center or all listed centers lie inside the volume.
   A missing object fails the single-object test. */
// @retail 0x2a0e40
void __stdcall hs_volume_has_object(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[1].long_integer;
		long trigger_volume_index = arguments[0].short_integer;
		bool inside = false;
		if (object_index != NONE)
		{
			s_slot_object_view *object = object_get(object_index);
			point3f *center = &object->bounds_center;
			if (trigger_volume_contains_point(trigger_volume_index, center))
				inside = true;
		}
		result.boolean = inside;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_volume_has_object_signature =
{
	_hs_type_boolean, 0, hs_volume_has_object, NULL, 2,
	{ _hs_type_trigger_volume, _hs_type_object }
};

// @retail 0x2a0ec0
void __stdcall hs_volume_has_any(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long list_index = arguments[1].long_integer;
		long trigger_volume_index = arguments[0].short_integer;
		result.boolean = trigger_volume_has_listed_objects(list_index, trigger_volume_index, false);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_volume_has_any_signature =
{
	_hs_type_boolean, 0, hs_volume_has_any, NULL, 2,
	{ _hs_type_trigger_volume, _hs_type_object_list }
};

// @retail 0x2a0f20
void __stdcall hs_volume_has_all(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long list_index = arguments[1].long_integer;
		long trigger_volume_index = arguments[0].short_integer;
		result.boolean = trigger_volume_has_listed_objects(list_index, trigger_volume_index, true);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_volume_has_all_signature =
{
	_hs_type_boolean, 0, hs_volume_has_all, NULL, 2,
	{ _hs_type_trigger_volume, _hs_type_object_list }
};

/* [35, 36] Give the script a list of objects whose centers lie inside the trigger volume.
   Both searches check up to 128 nearby objects. Only the second takes a mask of object types. */
// @retail 0x2a0f80
void __stdcall hs_evaluate_volume_objects(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long trigger_volume_index = arguments[0].short_integer;
		long list_index = trigger_volume_list_objects(trigger_volume_index, k_object_all_bits_mask);
		hs_thread_return_value(thread_index, list_index);
	}
}

extern s_hs_builtin_signature const g_hs_volume_objects_signature =
{
	_hs_type_object_list, 0, hs_evaluate_volume_objects, NULL, 1,
	{ _hs_type_trigger_volume }
};

// @retail 0x2a0fc0
void __stdcall hs_evaluate_typed_volume_objects(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, trigger_volume_list_objects(arguments[0].short_integer,
			arguments[1].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_typed_volume_objects_signature =
{
	_hs_type_object_list, 0, hs_evaluate_typed_volume_objects, NULL, 2,
	{ _hs_type_trigger_volume, _hs_type_long_integer }
};

/* [37-39] Look up an object by position, read the stored count or count living objects.
   Positions start at zero. Negative positions select the first object. Past the end gives NONE.
   The stored count includes dead objects and can grow even when references run out.
   The living count skips objects marked body_depleted, which can lag behind zero vitality. */
// @retail 0x2a1010
void __stdcall hs_evaluate_list_element(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, object_list_get_element(arguments[0].long_integer,
			arguments[1].short_integer));
}

extern s_hs_builtin_signature const g_hs_list_element_signature =
{
	_hs_type_object, 0, hs_evaluate_list_element, NULL, 2,
	{ _hs_type_object_list, _hs_type_short_integer }
};

// @retail 0x2a1060
void __stdcall hs_evaluate_list_count(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long list_index = arguments[0].long_integer;
		short count = 0;
		if (list_index != NONE)
			count = ((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask].count;
		result.short_integer = count;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_list_count_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_list_count, NULL, 1,
	{ _hs_type_object_list }
};

inline void object_globals_set_function_value(long index, real value)
{
	if (index >= 0 && index < NUMBEROF(g_object_globals->function_values))
		g_object_globals->function_values[index] = PIN(value, 0.0f, 1.0f);
}

inline void object_create_if_named(short name_index, bool force)
{
	if (name_index != NONE)
		object_create_by_scenario_name(name_index, force);
}

// @retail 0x2a10d0
void __stdcall hs_evaluate_living_count(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = object_list_get_survivor_count(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_living_count_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_living_count, NULL, 1,
	{ _hs_type_object_list }
};

/* [40, 41] Place an effect at a cutscene flag or a marker, a position and orientation on a model node.
   A parent or holder can supply the marker. A zero name allows fallback to the object's first node. */
// @retail 0x2a1120
void __stdcall hs_evaluate_flag_effect(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		effect_create_at_flag(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_flag_effect_signature =
{
	_hs_type_void, 0, hs_evaluate_flag_effect, NULL, 2,
	{ _hs_type_effect, _hs_type_cutscene_flag }
};

// @retail 0x2a1170
void __stdcall hs_evaluate_marker_effect(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		effect_create_at_marker(arguments[0].long_integer, arguments[1].long_integer, arguments[2].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_marker_effect_signature =
{
	_hs_type_void, 0, hs_evaluate_marker_effect, NULL, 3,
	{ _hs_type_effect, _hs_type_object, _hs_type_string_id }
};

/* [42-44] Apply damage around a cutscene flag or directly to one object or a list.
   The damage definition sets the radii. Distributed clients leave all three to the host. */
// @retail 0x2a11c0
void __stdcall hs_evaluate_flag_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_at_cutscene_flag(arguments[1].short_integer, arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_flag_damage_signature =
{
	_hs_type_void, 0, hs_evaluate_flag_damage, NULL, 2,
	{ _hs_type_damage, _hs_type_cutscene_flag }
};

// @retail 0x2a1210
void __stdcall hs_evaluate_object_hurt_single_target(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_apply_scripted_hit(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_single_target_hit_builtin =
{
	_hs_type_void, 0, hs_evaluate_object_hurt_single_target, NULL, 2,
	{ _hs_type_damage, _hs_type_object }
};

// @retail 0x2a1260
void __stdcall hs_evaluate_list_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_apply_to_list(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_list_damage_signature =
{
	_hs_type_void, 0, hs_evaluate_list_damage, NULL, 2,
	{ _hs_type_damage, _hs_type_object_list }
};

/* [46-48] Try to create an object at its named scenario placement.
   Normal creation needs a free name. Forced creation keeps the old object under a new identifier.
   Recreation requests deletion first. Objects tied to players keep their names and block replacement. */
// @retail 0x2a12f0
void __stdcall hs_evaluate_object_creation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_create_if_named(arguments[0].short_integer, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_creation_signature =
{
	_hs_type_void, 0, hs_evaluate_object_creation, NULL, 1,
	{ _hs_type_object_name }
};

// @retail 0x2a1340
void __stdcall hs_evaluate_forced_creation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_create_if_named(arguments[0].short_integer, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_forced_creation_signature =
{
	_hs_type_void, 0, hs_evaluate_forced_creation, NULL, 1,
	{ _hs_type_object_name }
};

// @retail 0x2a1390
void __stdcall hs_evaluate_object_recreation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_recreate_by_name(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_recreation_signature =
{
	_hs_type_void, 0, hs_evaluate_object_recreation, NULL, 1,
	{ _hs_type_object_name }
};

/* [49-51] Create, force creation or recreate an object for each scenario name
   containing the supplied text. The three creation rules are the same as in [46-48]. */
// @retail 0x2a13e0
void __stdcall hs_objects_create_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names(arguments[0].string, object_create_for_name);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_create_by_substring_signature =
{
	_hs_type_void, 0, hs_objects_create_by_substring, NULL, 1,
	{ _hs_type_string }
};
// @retail 0x2a1430
void __stdcall hs_objects_force_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names(arguments[0].string, object_force_named_creation);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_force_substring_creation_signature =
{
	_hs_type_void, 0, hs_objects_force_by_substring, NULL, 1,
	{ _hs_type_string }
};
// @retail 0x2a1480
void __stdcall hs_objects_recreate_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names(arguments[0].string, object_recreate_by_name);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_recreate_by_substring_signature =
{
	_hs_type_void, 0, hs_objects_recreate_by_substring, NULL, 1,
	{ _hs_type_string }
};

/* [52, 53] Request deletion of one object or all whose scenario names contain the text.
   Both spare player-controlled units and their descendants, items marked as held by players,
   and the ancestors of those units and items. The PC version also spares campaign respawn
   root units and their descendants. */
// @retail 0x2a14d0
void __stdcall hs_evaluate_object_deletion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE && !object_is_tied_to_player(object_index))
			object_request_deletion(object_index);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_deletion_signature =
{
	_hs_type_void, 0, hs_evaluate_object_deletion, NULL, 1,
	{ _hs_type_object }
};

// @retail 0x2a1520
void __stdcall hs_objects_delete_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names(arguments[0].string, object_delete_by_name);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_by_substring_signature =
{
	_hs_type_void, 0, hs_objects_delete_by_substring, NULL, 1,
	{ _hs_type_string }
};

/* [54, 55] Request deletion of objects of the selected types that have no parent
   and are not tied to players. Both zero and NONE select all types.
   Only a mask with the vehicle bit set first asks players with a parent to exit. */
// @retail 0x2a1570
void __stdcall hs_objects_delete_all(short function_index, long thread_index, bool initialize)
{
	hs_objects_delete_by_type(NONE);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_delete_all_objects_signature =
{
	_hs_type_void, 0, hs_objects_delete_all, NULL, 0
};

inline void object_disable_shadow_if_present(long object_index, bool disabled)
{
	if (object_index != NONE)
		object_set_shadow_disabled(object_index, disabled);
}

// @retail 0x2a1590
void __stdcall hs_objects_purge_type_mask(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_objects_delete_by_type(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_by_type_signature =
{
	_hs_type_void, 0, hs_objects_purge_type_mask, NULL, 1,
	{ _hs_type_long_integer }
};

/* [56] Requests deletion of all objects using the definition, even those tied to players.
   It immediately checks for garbage collection and compacts object memory if enabled. */
// @retail 0x2a15d0
void __stdcall hs_objects_purge_tag_instances(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		objects_purge_tag_instances(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_by_definition_signature =
{
	_hs_type_void, 0, hs_objects_purge_tag_instances, NULL, 1,
	{ _hs_type_object_definition }
};

/* [57] Hides an object when true and shows it when false. On PC its campaign partner follows.
   Attached lights disconnect or reconnect if the root is in the map, no ancestor is hidden
   and neither the object nor an ancestor awaits deletion. */
// @retail 0x2a1610
void __stdcall hs_evaluate_object_visibility(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
			object_hide_or_show(object_index, arguments[1].boolean);
		PORT_ONLY(campaign_players_hide_with_unit(object_index, arguments[1].boolean);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_visibility_signature =
{
	_hs_type_void, 0, hs_evaluate_object_visibility, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

/* [58] Controls whether the object casts a shadow. Passing true disables the shadow.
   An object whose definition forbids shadows cannot regain one. */
// @retail 0x2a1660
void __stdcall hs_evaluate_object_shadows(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_disable_shadow_if_present(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_shadows_signature =
{
	_hs_type_void, 0, hs_evaluate_object_shadows, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

/* [59] Sets one of four values that all objects share. Object functions read them
   as _object_function_script_0 through _object_function_script_3.
   Indices run from 0 through 3. Values are limited to the range 0 to 1. */
// @retail 0x2a16b0
void __stdcall hs_object_set_global_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_globals_set_function_value(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_global_value_signature =
{
	_hs_type_void, 0, hs_object_set_global_value, NULL, 2,
	{ _hs_type_long_integer, _hs_type_real }
};

/* [60] Blends a named value over a duration in frames at 30 frames per second.
   A new name takes its value immediately, replacing the oldest blend if the shared table is full. */
// @retail 0x2a1720
void __stdcall hs_object_blend_named_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_interpolated_value_start(arguments[0].long_integer, arguments[1].long_integer, arguments[2].real_value,
			arguments[3].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_blend_named_value_signature =
{
	_hs_type_void, 0, hs_object_blend_named_value, NULL, 4,
	{ _hs_type_object, _hs_type_string_id, _hs_type_real, _hs_type_real }
};

inline void unit_blend_channel_if_present(long unit_index, long channel_name, real weight, real seconds)
{
	if (unit_index != NONE)
		unit_animation_channel_blend_set_by_name(unit_index, channel_name, weight, seconds);
}

/* [61, 62] A script can clear one named value or all named values on an object, including other scripts' values. */
// @retail 0x2a1770
void __stdcall hs_object_clear_named_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_interpolated_value_clear(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_clear_named_value_signature =
{
	_hs_type_void, 0, hs_object_clear_named_value, NULL, 2,
	{ _hs_type_object, _hs_type_string_id }
};

// @retail 0x2a17c0
void __stdcall hs_object_clear_all_values(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_interpolated_values_clear_all(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_clear_object_values_signature =
{
	_hs_type_void, 0, hs_object_clear_all_values, NULL, 1,
	{ _hs_type_object }
};

/* [63] Holds the object's physics bodies in place or releases them.
   A change rebuilds any existing physics component. */
// @retail 0x2a1800
void __stdcall hs_evaluate_object_physics(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_fixed_motion(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_physics_signature =
{
	_hs_type_void, 0, hs_evaluate_object_physics, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

// [64, 65] Set whether the phantoms of a machine or vehicle push with full force even without power,
// or wake the object. A phantom is a volume that can push the objects inside it.
// machine_tick and vehicle_on_simulation_tick read the flag.
// Waking clears the rest flag and can activate physics bodies for units,
// machines, crates and creatures.
// @retail 0x2a1850
void __stdcall hs_object_set_phantom_minimum_power(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
		{
			s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
			word *flags = &object->rigid_body_flags;
			SET_FLAG(*flags, (long)k_rigid_body_phantom_minimum_power_bit, arguments[1].boolean);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_phantom_minimum_power_signature =
{
	_hs_type_void, 0, hs_object_set_phantom_minimum_power, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

// @retail 0x2a18d0
void __stdcall hs_evaluate_object_resume_body_motion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
			object_set_physics_at_rest(object_index, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_wake_signature =
{
	_hs_type_void, 0, hs_evaluate_object_resume_body_motion, NULL, 1,
	{ _hs_type_object }
};

// [66, 67] Set separate flags that restrict AI firing and melee attacks.
// Some melee decisions also check the firing restriction.
// @retail 0x2a1920
void __stdcall hs_actor_set_firing_block(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
		{
			s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
			byte *flags = &object->ai_combat_flags;
			SET_FLAG(*flags, (long)_unit_forbids_fire_bit, arguments[1].boolean);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_actor_firing_block_signature =
{
	_hs_type_void, 0, hs_actor_set_firing_block, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

// @retail 0x2a19a0
void __stdcall hs_actor_restrict_melee(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
		{
			s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
			byte *flags = &object->ai_combat_flags;
			SET_FLAG(*flags, (long)_unit_restrict_melee_bit, arguments[1].boolean);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_actor_melee_restriction_signature =
{
	_hs_type_void, 0, hs_actor_restrict_melee, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

inline real object_get_body_vitality(long object_index)
{
	s_object_common_datum *object = (s_object_common_datum *)object_try_get(object_index, k_object_all_bits_mask);
	real result = -1.0f;
	if (object)
	{
		result = 0.0f;
		if (!TEST_FIELD_BIT(object->body_depleted))
			result = object->body_vitality;
	}
	return result;
}

/* [69, 239] Report an object's or unit's remaining body vitality as a fraction of the maximum.
   Both forms give -1 for a missing object and zero for a depleted body. */
// @retail 0x2a1a20
void __stdcall hs_evaluate_body_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = object_get_body_vitality(arguments[0].long_integer);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_object_body_vitality_signature =
{
	_hs_type_real, 0, hs_evaluate_body_vitality, NULL, 1,
	{ _hs_type_object }
};
extern s_hs_builtin_signature const g_hs_unit_body_vitality_signature =
{
	_hs_type_real, 0, hs_evaluate_body_vitality, NULL, 1,
	{ _hs_type_unit }
};

inline real object_get_shield_vitality(long object_index)
{
	s_object_common_datum *object = (s_object_common_datum *)object_try_get(object_index, k_object_all_bits_mask);
	real result = -1.0f;
	if (object)
	{
		result = 0.0f;
		if (!TEST_FIELD_BIT(object->body_depleted))
			result = object->shield_vitality;
	}
	return result;
}

/* [70, 240] Report the shield vitality of an object or unit.
   An overcharged shield can exceed 1. A depleted body gives zero shield vitality.
   A missing object or unit gives -1. */
// @retail 0x2a1a90
void __stdcall hs_evaluate_shield_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = object_get_shield_vitality(arguments[0].long_integer);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_object_shield_vitality_signature =
{
	_hs_type_real, 0, hs_evaluate_shield_vitality, NULL, 1,
	{ _hs_type_object }
};
extern s_hs_builtin_signature const g_hs_unit_shield_vitality_signature =
{
	_hs_type_real, 0, hs_evaluate_shield_vitality, NULL, 1,
	{ _hs_type_unit }
};

/* [71] Fades recent shield damage toward a target and holds it there.
   Seconds round to at most 127 ticks. Zero ticks sets the target at once. Negative counts stall.
   A target and duration of zero clear the value and restore normal decay. */
// @retail 0x2a1b00
void __stdcall hs_evaluate_object_fade(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_recent_shield_damage_fade_start(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_fade_signature =
{
	_hs_type_void, 0, hs_evaluate_object_fade, NULL, 3,
	{ _hs_type_object, _hs_type_real, _hs_type_real }
};

// [72] True allows detached objects except machines to reenter the physics world.
// The stored flag means skip this step, so the argument is inverted.
// @retail 0x2a1b50
void __stdcall hs_enable_physics_on_detach(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
		{
			s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
			word *flags = &object->rigid_body_flags;
			SET_FLAG(*flags, (long)_object_skip_physics_on_detach_bit, !arguments[1].boolean);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_physics_on_detach_signature =
{
	_hs_type_void, 0, hs_enable_physics_on_detach, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

/* [73, 74] Find an object's parent or try to attach the second object to the first.
   Root and missing objects have parent NONE. Attachment aligns the named markers.
   A child marker of zero or NONE selects its origin. Missing markers use the first node.
   Carried or attached children cannot attach. A rejected link can leave the child
   inactive and moved. */
// @retail 0x2a1bd0
void __stdcall hs_evaluate_object_parent(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		long parent_index = NONE;
		if (object_index != NONE)
			parent_index = object_get(object_index)->parent_index;
		hs_thread_return_value(thread_index, parent_index);
	}
}

extern s_hs_builtin_signature const g_hs_object_parent_signature =
{
	_hs_type_object, 0, hs_evaluate_object_parent, NULL, 1,
	{ _hs_type_object }
};

// @retail 0x2a1c30
void __stdcall hs_evaluate_object_attachment(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_attach_at_markers(arguments[0].long_integer, arguments[1].long_integer, arguments[2].long_integer,
			arguments[3].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_attach_objects_signature =
{
	_hs_type_void, 0, hs_evaluate_object_attachment, NULL, 4,
	{ _hs_type_object, _hs_type_string_id, _hs_type_object, _hs_type_string_id }
};

/* [75] Gives the script the first child attached to the marker's node less than one unit from the marker.
   The test measures both positions relative to that node.
   A missing marker selects the origin of the first node. No matching child gives NONE. */
// @retail 0x2a1c80
void __stdcall hs_evaluate_marker_child(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, object_find_child_at_marker(arguments[0].long_integer,
			arguments[1].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_marker_child_signature =
{
	_hs_type_object, 0, hs_evaluate_marker_child, NULL, 2,
	{ _hs_type_object, _hs_type_string_id }
};

/* [76] Detaches the second object from the first if the first is its current parent. */
// @retail 0x2a1cc0
void __stdcall hs_evaluate_object_detachment(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long parent_index = arguments[0].long_integer;
		long object_index = arguments[1].long_integer;
		if (parent_index != NONE && object_index != NONE &&
			OBJECT_DATUM_AT(object_index)->parent_index == parent_index)
			object_detach_from_parent(object_index);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_detach_object_signature =
{
	_hs_type_void, 0, hs_evaluate_object_detachment, NULL, 2,
	{ _hs_type_object, _hs_type_object }
};

/* [77] Sets the scale of an object and all its descendants immediately.
   A scale of zero or less has no effect.
   Objects that store node orientations can blend their poses from the old size.
   The blend duration uses 30 ticks per second. */
// @retail 0x2a1d30
void __stdcall hs_evaluate_object_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_scale_with_children(arguments[0].long_integer, arguments[1].real_value, arguments[2].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_scale_signature =
{
	_hs_type_void, 0, hs_evaluate_object_scale, NULL, 3,
	{ _hs_type_object, _hs_type_real, _hs_type_short_integer }
};

/* [78, 79] Set the object's velocity along its forward, left and up axes.
   The forward-only form clears the other two components. */
// @retail 0x2a1d80
void __stdcall hs_evaluate_forward_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_velocity_along_axes(arguments[0].long_integer, arguments[1].real_value, 0.0f, 0.0f);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_forward_speed_signature =
{
	_hs_type_void, 0, hs_evaluate_forward_speed, NULL, 2,
	{ _hs_type_object, _hs_type_real }
};

// @retail 0x2a1dd0
void __stdcall hs_evaluate_local_velocity(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_velocity_along_axes(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value,
			arguments[3].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_local_velocity_signature =
{
	_hs_type_void, 0, hs_evaluate_local_velocity, NULL, 4,
	{ _hs_type_object, _hs_type_real, _hs_type_real, _hs_type_real }
};

// [80] Sets the flag that requests deletion when the object fails the cluster activity test
// while active or when it joins the map's clusters.
// Client copies leave deletion to the host.
// @retail 0x2a1e20
void __stdcall hs_object_delete_on_deactivation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
		{
			s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
			dword *flags = &object->object_flags;
			SET_FLAG(*flags, (long)_object_delete_on_deactivation_bit, true);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_on_deactivation_signature =
{
	_hs_type_void, 0, hs_object_delete_on_deactivation, NULL, 1,
	{ _hs_type_object }
};

/* [82, 83] Test or count damage targets missing the named marker, including those on direct
   children supplied by the model variant. A parent or holder can supply the marker.
   An empty name falls back to the first node. */
// @retail 0x2a1e80
void __stdcall hs_object_has_missing_markers(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long marker_name = arguments[1].long_integer;
		long object_index = arguments[0].long_integer;
		short count = damage_count_missing_markers(object_index, marker_name);
		bool has_missing_markers = count > 0;
		result.byte_value = has_missing_markers;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_has_missing_markers_signature =
{
	_hs_type_boolean, 0, hs_object_has_missing_markers, NULL, 2,
	{ _hs_type_object, _hs_type_string_id }
};

// @retail 0x2a1ee0
void __stdcall hs_evaluate_missing_marker_count(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = damage_count_missing_markers(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_missing_marker_count_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_missing_marker_count, NULL, 2,
	{ _hs_type_object, _hs_type_string_id }
};

/* [84] Damages a named region by a fraction of its vitality. Region damage can request deletion of the whole object. */
// @retail 0x2a1f40
void __stdcall hs_evaluate_region_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_apply_to_named_region(arguments[0].long_integer, arguments[1].long_integer, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_region_damage_signature =
{
	_hs_type_void, 0, hs_evaluate_region_damage, NULL, 3,
	{ _hs_type_object, _hs_type_string_id, _hs_type_real }
};

/* [85, 86] Set the script's protection against death or test whether a protected object
   has body vitality at or below 0.0002. Protection from either the script or the model counts. */
// @retail 0x2a1f90
void __stdcall hs_object_prevent_death(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
		{
			s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
			word *flags = &object->vitality_flags_word;
			SET_FLAG(*flags, (long)_object_cannot_die_bit, arguments[1].boolean);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_prevent_death_signature =
{
	_hs_type_void, 0, hs_object_prevent_death, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

// @retail 0x2a2010
void __stdcall hs_object_is_at_vitality_floor(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = object_is_at_vitality_floor(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_vitality_floor_test_signature =
{
	_hs_type_boolean, 0, hs_object_is_at_vitality_floor, NULL, 1,
	{ _hs_type_object }
};

/* [87, 88] Request ordinary or forced garbage collection.
   The last request decides whether to force the next collection. */
// @retail 0x2a2060
void __stdcall hs_evaluate_garbage_collection(short function_index, long thread_index, bool initialize)
{
	s_object_globals *globals = g_object_globals;
	globals->garbage_collection_requested = true;
	globals->force_garbage_collection = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_garbage_collection_signature =
{
	_hs_type_void, 0, hs_evaluate_garbage_collection, NULL, 0
};

// @retail 0x2a2080
void __stdcall hs_evaluate_forced_collection(short function_index, long thread_index, bool initialize)
{
	s_object_globals *globals = g_object_globals;
	globals->garbage_collection_requested = true;
	globals->force_garbage_collection = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_forced_collection_signature =
{
	_hs_type_void, 0, hs_evaluate_forced_collection, NULL, 0
};

inline void object_globals_set_ambient_color(real red, real green, real blue)
{
	s_object_globals *globals = g_object_globals;
	globals->ambient_color.x = red;
	globals->ambient_color.y = green;
	globals->ambient_color.z = blue;
}

/* [89] Requests deletion of abandoned items, bodies and debris that qualify for cleanup.
   Each tick selects one group to check. A distributed client leaves cleanup to the host. */
// @retail 0x2a20a0
void __stdcall hs_evaluate_abandoned_cleanup(short function_index, long thread_index, bool initialize)
{
	game_engine_remove_abandoned_objects();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_abandoned_object_cleanup_signature =
{
	_hs_type_void, 0, hs_evaluate_abandoned_cleanup, NULL, 0
};

/* [90, 91] Disable or enable damage to the listed objects.
   The same setting applies to objects attached by their model variants. */
// @retail 0x2a20c0
void __stdcall hs_objects_disable_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_damage_enabled(arguments[0].long_integer, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_disable_damage_signature =
{
	_hs_type_void, 0, hs_objects_disable_damage, NULL, 1,
	{ _hs_type_object_list }
};

// @retail 0x2a2100
void __stdcall hs_objects_enable_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_damage_enabled(arguments[0].long_integer, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_enable_damage_signature =
{
	_hs_type_void, 0, hs_objects_enable_damage, NULL, 1,
	{ _hs_type_object_list }
};

/* [92, 93] Control whether the object fades with distance or is excluded from collision tests.
   Disabling fading keeps the object opaque at any distance.
   Collision exclusion affects only tests that check its separate flag. */
// @retail 0x2a2140
void __stdcall hs_object_disable_fading(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_never_fades(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_disable_distance_fading_signature =
{
	_hs_type_void, 0, hs_object_disable_fading, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

// @retail 0x2a2190
void __stdcall hs_evaluate_collision_exclusion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_collision_exclusion(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_collision_exclusion_signature =
{
	_hs_type_void, 0, hs_evaluate_collision_exclusion, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

/* [94, 95] Set whether the object joins all map regions (clusters) when it connects to the map
   or uses scripted lighting instead of local lighting. The settings are independent.
   Membership is limited to the first 256 clusters and available links. */
// @retail 0x2a21e0
void __stdcall hs_object_use_all_clusters(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_in_all_clusters(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_all_clusters_signature =
{
	_hs_type_void, 0, hs_object_use_all_clusters, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

// @retail 0x2a2230
void __stdcall hs_evaluate_scripted_lighting(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_uses_scripted_lighting(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_scripted_lighting_signature =
{
	_hs_type_void, 0, hs_evaluate_scripted_lighting, NULL, 2,
	{ _hs_type_object, _hs_type_boolean }
};

/* [96-98] Set the two directional lights and the ambient light for scripted lighting.
   Each directional light takes pitch and yaw in degrees, then three color components.
   The ambient light takes just the color. */
// @retail 0x2a2280
void __stdcall hs_evaluate_primary_light(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scripted_lighting_set_primary_light(arguments[0].real_value, arguments[1].real_value,
			arguments[2].real_value, arguments[3].real_value, arguments[4].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_primary_light_signature =
{
	_hs_type_void, 0, hs_evaluate_primary_light, NULL, 5,
	{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real,
	  _hs_type_real }
};

// @retail 0x2a22d0
void __stdcall hs_evaluate_secondary_light(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scripted_lighting_set_secondary_light(arguments[0].real_value, arguments[1].real_value,
			arguments[2].real_value, arguments[3].real_value, arguments[4].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_secondary_light_signature =
{
	_hs_type_void, 0, hs_evaluate_secondary_light, NULL, 5,
	{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real,
	  _hs_type_real }
};

// @retail 0x2a2320
void __stdcall hs_lighting_set_ambient(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_globals_set_ambient_color(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ambient_light_signature =
{
	_hs_type_void, 0, hs_lighting_set_ambient, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

inline void object_set_shield_fraction(long object_index, real fraction)
{
	if (object_index != NONE)
	{
		s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
		fraction = PIN(fraction, 0.0f, 1.0f);
		object->shield_vitality = object->maximum_shield_vitality * fraction;
	}
}

/* [99, 100] Request resources including bitmaps and all model sections for listed objects
   and their descendants. Sounds get a cache check only. */
// @retail 0x2a2380
void __stdcall hs_objects_preload_with_textures(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_request_resources(arguments[0].long_integer, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_preload_objects_signature =
{
	_hs_type_void, 0, hs_objects_preload_with_textures, NULL, 1,
	{ _hs_type_object_list }
};
extern s_hs_builtin_signature const g_hs_preload_objects_alias_signature =
{
	_hs_type_void, 0, hs_objects_preload_with_textures, NULL, 1,
	{ _hs_type_object_list }
};

/* [101] Requests resources other than bitmaps for listed objects and their descendants.
   It takes only the first detail level per region variant and only checks the sound cache. */
// @retail 0x2a23c0
void __stdcall hs_objects_preload_without_textures(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_request_resources(arguments[0].long_integer, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_nontexture_preload_signature =
{
	_hs_type_void, 0, hs_objects_preload_without_textures, NULL, 1,
	{ _hs_type_object_list }
};

/* [102-104] Request resources from the object definition's preload list. Sounds get a cache check only.
   Entries 102 and 104 include bitmaps and all model sections.
   Entry 103 skips bitmaps and takes only the first detail level per region variant. */
// @retail 0x2a2400
void __stdcall hs_definition_predict_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[0].long_integer;
		// The preload list is a plain tag array with the layout of s_predicted_resource_block.
		if (definition_index != NONE)
			predicted_resources_request((s_predicted_resource_block const *)
				&((s_object_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes)->preload_list,
				_predicted_resources_prioritize_textures);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_preload_definition_signature =
{
	_hs_type_void, 0, hs_definition_predict_resources, NULL, 1,
	{ _hs_type_object_definition }
};

// @retail 0x2a2470
void __stdcall hs_definition_preload_without_textures(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[0].long_integer;
		if (definition_index != NONE)
			predicted_resources_request((s_predicted_resource_block const *)
				&((s_object_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes)->preload_list,
				_predicted_resources_without_bitmaps);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_definition_nontexture_preload_signature =
{
	_hs_type_void, 0, hs_definition_preload_without_textures, NULL, 1,
	{ _hs_type_object_definition }
};

/* [105, 106] Place an object at a cutscene flag or only turn it to the flag's facing.
   Both clear linear and angular velocity. Placement also detaches the object from its parent.
   A player's biped faces the flag's direction even if placement nearby fails.
   On PC, the extra campaign partner of the unit follows. */
// @retail 0x2a24e0
void __stdcall hs_evaluate_object_place_at_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		// Find the partner before the move can cost the unit its controlling player.
		PORT_ONLY(long partner = campaign_script_partner(arguments[0].long_integer);)
		hs_object_apply_cutscene_flag(arguments[0].long_integer, arguments[1].short_integer, true, true);
		PORT_ONLY(campaign_player_follows_to_flag(partner, arguments[0].long_integer, arguments[1].short_integer);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_place_at_flag_builtin =
{
	_hs_type_void, 0, hs_evaluate_object_place_at_flag, NULL, 2,
	{ _hs_type_object, _hs_type_cutscene_flag }
};

// @retail 0x2a2530
void __stdcall hs_evaluate_object_orientation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_object_apply_cutscene_flag(arguments[0].long_integer, arguments[1].short_integer, false, true);
		PORT_ONLY(if (arguments[1].short_integer != NONE)
			hs_object_apply_cutscene_flag(campaign_script_partner(arguments[0].long_integer), arguments[1].short_integer, false, true);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_orientation_signature =
{
	_hs_type_void, 0, hs_evaluate_object_orientation, NULL, 2,
	{ _hs_type_object, _hs_type_cutscene_flag }
};

/* [107] Sets the object's shield vitality from a fraction of its maximum.
   It clamps the fraction to 0 through 1 and multiplies it by the maximum shield vitality.
   It writes the product directly into the field that normally holds a fraction. */
// @retail 0x2a2580
void __stdcall hs_evaluate_shield_fraction(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_shield_fraction(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_shield_fraction_signature =
{
	_hs_type_void, 0, hs_evaluate_shield_fraction, NULL, 2,
	{ _hs_type_object, _hs_type_real }
};

// [108, 109] Delay shield recharge for the given seconds or suspend it indefinitely.
// The temporary delay rounds to 0 through 32766 ticks.
// @retail 0x2a2610
void __stdcall hs_evaluate_shield_stun(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_delay_shield_recharge(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_shield_stun_signature =
{
	_hs_type_void, 0, hs_evaluate_shield_stun, NULL, 2,
	{ _hs_type_object, _hs_type_real }
};

// @retail 0x2a2660
void __stdcall hs_object_suspend_shield_recharge(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
			((s_object_common_datum *)object_get(object_index))->shield_stun_ticks = k_permanent_shield_stun_ticks;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_suspend_shield_recharge_signature =
{
	_hs_type_void, 0, hs_object_suspend_shield_recharge, NULL, 1,
	{ _hs_type_object }
};

// Advances the seed and generates a random integer between the bounds.
// When the bounds increase, the range excludes the upper bound.
inline short random_short_from_seed(dword *seed, short lower, short upper)
{
	*seed = *seed * k_random_multiplier + k_random_increment;
	return lower + (short)(((upper - lower) * (*seed >> (long)k_random_result_shift)) >> (long)k_random_result_shift);
}

/* [110] Selects which version of a named model region the game shows.
   Each version is called a permutation. An empty region name selects every region.
   An empty permutation name clears the selection. */
// @retail 0x2a26c0
void __stdcall hs_evaluate_object_select_region_permutation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		if (object_index != NONE)
			object_set_permutation_by_name(object_index, arguments[1].long_integer, arguments[2].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_region_permutation_signature =
{
	_hs_type_void, 0, hs_evaluate_object_select_region_permutation, NULL, 3,
	{ _hs_type_object, _hs_type_string_id, _hs_type_string_id }
};

/* [111] Requests a damage state for a named region of the object's model.
   An empty or unknown region name extends the request to every region. */
// @retail 0x2a2710
void __stdcall hs_evaluate_region_state(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_named_region_state(arguments[0].long_integer, arguments[1].long_integer, arguments[2].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_region_state_signature =
{
	_hs_type_void, 0, hs_evaluate_region_state, NULL, 3,
	{ _hs_type_object, _hs_type_string_id, _hs_type_model_state }
};

/* [112, 113] Report true if any listed unit looks toward the object or flag at an angle
   strictly less than the limit in degrees. Both tests ignore obstacles. */
// @retail 0x2a2760
void __stdcall hs_units_can_see_object(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = object_list_can_see_object(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].real_value);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_can_see_object_signature =
{
	_hs_type_boolean, 0, hs_units_can_see_object, NULL, 3,
	{ _hs_type_object_list, _hs_type_object, _hs_type_real }
};

// @retail 0x2a27c0
void __stdcall hs_units_can_see_flag(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = object_list_can_see_flag(arguments[0].long_integer, arguments[1].short_integer,
			arguments[2].real_value);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_can_see_flag_signature =
{
	_hs_type_boolean, 0, hs_units_can_see_flag, NULL, 3,
	{ _hs_type_object_list, _hs_type_cutscene_flag, _hs_type_real }
};

/* [114, 115] Both queries return the distance to the nearest list member, or -1 if there is no valid pair. */
// @retail 0x2a2820
void __stdcall hs_evaluate_object_distance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, objects_distance_to_object(arguments[0].long_integer, arguments[1].long_integer));
}

extern s_hs_builtin_signature const g_hs_object_distance_signature =
{
	_hs_type_real, 0, hs_evaluate_object_distance, NULL, 2,
	{ _hs_type_object_list, _hs_type_object }
};

// @retail 0x2a2870
void __stdcall hs_evaluate_flag_distance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, objects_distance_to_flag(arguments[0].long_integer, arguments[1].short_integer));
}

extern s_hs_builtin_signature const g_hs_flag_distance_signature =
{
	_hs_type_real, 0, hs_evaluate_flag_distance, NULL, 2,
	{ _hs_type_object_list, _hs_type_cutscene_flag }
};

// The part of a shader tag that lists resources to request ahead of time.
struct s_shader_resource_view
{
	byte unknown00[0x2c];
	s_predicted_resource_block expected_resources;
};
CHECK_OFFSET(s_shader_resource_view, expected_resources, 0x2c);

/* [117, 118] Request resources that the game expects to need for a cluster or a shader.
   The point selects the cluster that contains it. The cluster request skips bitmaps.
   The shader request includes them. */
// @retail 0x2a28c0
void __stdcall hs_evaluate_cluster_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cluster_request_resources_at_point(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cluster_resources_signature =
{
	_hs_type_void, 0, hs_evaluate_cluster_resources, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

// @retail 0x2a2910
void __stdcall hs_evaluate_shader_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[0].long_integer;
		if (definition_index != NONE)
			predicted_resources_request(
				&((s_shader_resource_view *)g_tag_instances[definition_index & k_tag_index_mask].bytes)->expected_resources,
				_predicted_resources_all);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_shader_resources_signature =
{
	_hs_type_void, 0, hs_evaluate_shader_resources, NULL, 1,
	{ _hs_type_shader }
};

// A bitmap tag that shows each image as the texture cache predicts it.
// Keeping that view on the group preserves the order of the texture cache reads.
struct s_hs_bitmap_group_view
{
	byte unknown00[offsetof(s_bitmap_tag, bitmap_count)];
	long bitmap_count;
	s_bitmap_predict_view *bitmaps;
};
CHECK_OFFSET(s_hs_bitmap_group_view, bitmaps, offsetof(s_bitmap_tag, bitmaps));
CHECK_SIZE(s_bitmap_predict_view, sizeof(s_bitmap_element));

/* Requests missing textures for a bitmap tag. Only textures valid past this frame
   let an image skip the cache check. */
// @retail 0x2a04f0
void texture_cache_request_bitmap_group(long bitmap_tag_index)
{
	if (bitmap_tag_index != NONE)
	{
		s_hs_bitmap_group_view *group = (s_hs_bitmap_group_view *)g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
		for (long i = 0; i < group->bitmap_count; i++)
		{
			s_bitmap_predict_view *bitmap = &group->bitmaps[i];
			if (bitmap->last_valid_frame <= g_texture_cache_frame_index || !bitmap->texture)
			{
				_mm_prefetch((char const *)&bitmap->flags, _MM_HINT_T0);
				_mm_prefetch((char const *)&bitmap->block_index_0, _MM_HINT_T0);
				_mm_prefetch((char const *)&bitmap->block_index_1, _MM_HINT_T0);
				_mm_prefetch((char const *)&bitmap->block_index_2, _MM_HINT_T0);
				_mm_prefetch((char const *)bitmap->texture, _MM_HINT_T0);
				if (!texture_cache_bitmap_get_texture((s_bitmap_data *)bitmap, k_bitmap_fetch_load_flag, 0.0f))
					texture_cache_bitmap_fetch_texture((s_bitmap_data *)bitmap, k_bitmap_fetch_load_flag, 0.0f);
			}
		}
	}
}

/* [119] Requests textures for the images in a bitmap tag. One tag can contain several images. */
// @retail 0x2a2970
void __stdcall hs_evaluate_bitmap_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		texture_cache_request_bitmap_group(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bitmap_resources_signature =
{
	_hs_type_void, 0, hs_evaluate_bitmap_resources, NULL, 1,
	{ _hs_type_bitmap }
};

/* [123] Returns a new list of registered objective objects, or NONE if allocation fails.
   Without a game engine the list stays empty. */
// @retail 0x2a29b0
void __stdcall hs_evaluate_objective_list(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, game_engine_get_objective_list());
}

extern s_hs_builtin_signature const g_hs_objective_list_signature =
{
	_hs_type_object_list, 0, hs_evaluate_objective_list, NULL, 0
};

/* [124, 125] Generate a random integer or real using the deterministic seed.
   Increasing integer bounds exclude the upper bound. Reals use a fraction from 0 through 1,
   subject to rounding. */
// @retail 0x2a29d0
void __stdcall hs_evaluate_random_short(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = random_short_from_seed(&g_random_seeds->deterministic_seed,
			arguments[0].short_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_random_short_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_random_short, NULL, 2,
	{ _hs_type_short_integer, _hs_type_short_integer }
};

// Generates a random real between the bounds using the updated deterministic seed's high half.
// The fraction can reach 1, but rounding can change the upper endpoint.
inline real real_random_range(real lower, real upper)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	*seed = *seed * k_random_multiplier + k_random_increment;
	return lower + (upper - lower) * ((real)(*seed >> (long)k_random_result_shift) * (1.0f / k_random_word_maximum_real));
}

// @retail 0x2a2a50
void __stdcall hs_evaluate_random_real(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = real_random_range(arguments[0].real_value, arguments[1].real_value);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_random_real_signature =
{
	_hs_type_real, 0, hs_evaluate_random_real, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

/* [126, 127] Reset the level's physics settings or scale gravity. The reset restores gravity
   and both densities, stops the surrounding medium and ends any ground adhesion delay.
   The scale always multiplies the default gravity, so repeated calls do not compound. */
// @retail 0x2a2ad0
void __stdcall hs_evaluate_physics_reset(short function_index, long thread_index, bool initialize)
{
	s_physics_globals *globals = g_physics_globals;
	globals->gravity = k_default_gravity;
	globals->water_density = k_default_water_density;
	globals->air_density = k_default_air_density;
	globals->ground_adhesion_resume_time = 0;
	globals->medium_velocity = *g_real_math_zero_vector3d;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_physics_reset_signature =
{
	_hs_type_void, 0, hs_evaluate_physics_reset, NULL, 0
};

// @retail 0x2a2b30
void __stdcall hs_evaluate_gravity_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_physics_globals->gravity = arguments[0].real_value * k_default_gravity;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_gravity_scale_signature =
{
	_hs_type_void, 0, hs_evaluate_gravity_scale, NULL, 1,
	{ _hs_type_real }
};

inline void physics_set_medium_velocity(real velocity_x, real velocity_y, real velocity_z)
{
	s_physics_globals *globals = g_physics_globals;
	globals->medium_velocity.i = velocity_x;
	globals->medium_velocity.j = velocity_y;
	globals->medium_velocity.k = velocity_z;
}

/* [128] Sets all three components of the surrounding medium's velocity. */
// @retail 0x2a2b80
void __stdcall hs_evaluate_medium_velocity(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		physics_set_medium_velocity(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_medium_velocity_signature =
{
	_hs_type_void, 0, hs_evaluate_medium_velocity, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

/* [129] Suspends ground adhesion for up to five seconds, measured from the current game tick. */
// @retail 0x2a2be0
void __stdcall hs_evaluate_ground_adhesion_delay(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real seconds = arguments[0].real_value;
		seconds = PIN(seconds, 0.0f, k_maximum_ground_adhesion_delay_seconds);
		s_game_time_globals *game_time = g_game_time_globals;
		long game_time_now = game_time->game_time;
		g_physics_globals->ground_adhesion_resume_time = real_to_long(game_time->ticks_per_second * seconds) + game_time_now;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ground_adhesion_delay_signature =
{
	_hs_type_void, 0, hs_evaluate_ground_adhesion_delay, NULL, 1,
	{ _hs_type_real }
};

/* [136, 137] Control whether surfaces can break or restore all broken surfaces.
   Restoring them also lets them break again. */
// @retail 0x2a2c70
void __stdcall hs_surfaces_enable_breaking(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_breakable_surface_state->breaking_enabled = arguments[0].byte_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_surface_breaking_signature =
{
	_hs_type_void, 0, hs_surfaces_enable_breaking, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a2cb0
void __stdcall hs_surfaces_restore_all(short function_index, long thread_index, bool initialize)
{
	memset(g_breakable_surface_state, k_all_surfaces_intact, (long)sizeof(s_breakable_surface_state));
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_restore_surfaces_signature =
{
	_hs_type_void, 0, hs_surfaces_restore_all, NULL, 0
};

/* [138-140] Return true if a recording takes control of the unit.
   The last two forms request deletion or fixed vehicle motion at the end.
   Units tied to players escape deletion. Only the same unit can reuse the shared slot
   before cleanup, keeping the old end flags. The volatile reads match the original's code. */
// @retail 0x2a2ce0
void __stdcall hs_unit_play_recording(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value volatile *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = recorded_animation_start(arguments[0].long_integer, (word)arguments[1].long_integer,
			k_recorded_animation_no_end_action);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_play_recording_signature =
{
	_hs_type_boolean, 0, hs_unit_play_recording, NULL, 2,
	{ _hs_type_unit, _hs_type_cutscene_recording }
};

// @retail 0x2a2d40
void __stdcall hs_unit_play_then_delete(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value volatile *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = recorded_animation_start(arguments[0].long_integer, (word)arguments[1].long_integer,
			k_recorded_animation_delete_unit_flag);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_recording_delete_unit_signature =
{
	_hs_type_boolean, 0, hs_unit_play_then_delete, NULL, 2,
	{ _hs_type_unit, _hs_type_cutscene_recording }
};

// @retail 0x2a2da0
void __stdcall hs_vehicle_play_then_freeze(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value volatile *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = recorded_animation_start(arguments[0].long_integer, (word)arguments[1].long_integer,
			k_recorded_animation_fix_vehicle_motion_flag);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_recording_freeze_vehicle_signature =
{
	_hs_type_boolean, 0, hs_vehicle_play_then_freeze, NULL, 2,
	{ _hs_type_vehicle, _hs_type_cutscene_recording }
};

/* [141] Marks playback as finished so the next update can apply the end flags and release the recording. */
// @retail 0x2a2e00
void __stdcall hs_unit_stop_recording(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		s_recorded_animation *animation = recorded_animation_find(NULL, object_index);
		if (animation)
			animation->flags |= (long)k_recorded_animation_finished_flag | (long)k_recorded_animation_stopped_by_script_flag;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stop_recording_signature =
{
	_hs_type_void, 0, hs_unit_stop_recording, NULL, 1,
	{ _hs_type_unit }
};

/* [142] Returns frames left at 30 per second, or zero without a recording.
   Stopping preserves the count until cleanup or the unit's next recording. */
// @retail 0x2a2e50
void __stdcall hs_evaluate_recording_frames(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = (short)recorded_animation_get_frames(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_recording_frames_left_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_recording_frames, NULL, 1,
	{ _hs_type_unit }
};

/* [143] Sets whether the game renders lights and returns true if rendering is enabled. */
// @retail 0x2a2ea0
void __stdcall hs_lights_set_enabled(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool enabled = arguments[0].boolean;
		g_light_globals->is_rendering_enabled = enabled;
		result.boolean = enabled;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_set_lights_enabled_signature =
{
	_hs_type_boolean, 0, hs_lights_set_enabled, NULL, 1,
	{ _hs_type_boolean }
};

/* [144, 145] Attach the object camera to a named scenario object's marker or clear it.
   The game draws this second view apart from the player's view and copies it to a texture.
   An unnamed or missing marker selects the first node. Without a node the camera turns off.
   Field of view clamps to 10 through 160 degrees. Zero keeps the angle that the renderer uses.
   Outside a cutscene the renderer clears the camera after the pass. */
// @retail 0x2a2f00
void __stdcall hs_evaluate_object_camera(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_camera_set(arguments[0].long_integer, arguments[1].long_integer, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_object_camera_signature =
{
	_hs_type_void, 0, hs_evaluate_object_camera, NULL, 3,
	{ _hs_type_object, _hs_type_string_id, _hs_type_real }
};

// @retail 0x2a2f50
void __stdcall hs_object_camera_clear(short function_index, long thread_index, bool initialize)
{
	memset(g_object_camera, 0, sizeof(g_object_camera));
	g_object_camera[k_object_camera_index_slot] = NONE;
	g_object_camera_replaces_view = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_clear_object_camera_signature =
{
	_hs_type_void, 0, hs_object_camera_clear, NULL, 0
};

/* [146] Sets or removes a marker for finer cutscene shadows within a projected sphere
   of the given radius. Up to 16 objects can have one marker each. */
// @retail 0x2a2f80
void __stdcall hs_shadow_marker_set(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_shadow_marker_set(arguments[1].long_integer, arguments[2].long_integer, arguments[0].boolean,
			arguments[3].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_shadow_marker_signature =
{
	_hs_type_void, 0, hs_shadow_marker_set, NULL, 4,
	{ _hs_type_boolean, _hs_type_object, _hs_type_string_id, _hs_type_real }
};

/* [184-188] Play a scenery animation once or in a loop from frame zero or a clamped frame.
   Starting playback relative to another object's first node detaches the scenery
   and removes it from active physics. */
// @retail 0x2a2fd0
void __stdcall hs_scenery_play_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0].long_integer, arguments[2].long_integer, k_first_animation_frame, NONE,
			true, false, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_play_animation_signature =
{
	_hs_type_void, 0, hs_scenery_play_animation, NULL, 3,
	{ _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id }
};

// @retail 0x2a3020
void __stdcall hs_scenery_loop_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0].long_integer, arguments[2].long_integer, k_first_animation_frame, NONE,
			true, true, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_loop_animation_signature =
{
	_hs_type_void, 0, hs_scenery_loop_animation, NULL, 3,
	{ _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id }
};

// @retail 0x2a3070
void __stdcall hs_scenery_play_relative(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0].long_integer, arguments[2].long_integer, k_first_animation_frame,
			arguments[3].long_integer, true, false, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_play_relative_signature =
{
	_hs_type_void, 0, hs_scenery_play_relative, NULL, 4,
	{ _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id, _hs_type_object }
};

// @retail 0x2a30c0
void __stdcall hs_scenery_loop_relative(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0].long_integer, arguments[2].long_integer, k_first_animation_frame,
			arguments[3].long_integer, true, true, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_loop_relative_signature =
{
	_hs_type_void, 0, hs_scenery_loop_relative, NULL, 4,
	{ _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id, _hs_type_object }
};

// @retail 0x2a3110
void __stdcall hs_scenery_play_from_frame(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0].long_integer, arguments[2].long_integer, arguments[3].short_integer,
			NONE, true, false, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_start_frame_signature =
{
	_hs_type_void, 0, hs_scenery_play_from_frame, NULL, 4,
	{ _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id, _hs_type_short_integer }
};

/* [189, 190] Restore the scenery's idle loop or return the rounded frames left minus two.
   A negative result or a missing clip gives zero. */
// @retail 0x2a3170
void __stdcall hs_scenery_restore_default(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_play_default_animation(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_default_animation_signature =
{
	_hs_type_void, 0, hs_scenery_restore_default, NULL, 1,
	{ _hs_type_scenery }
};

// @retail 0x2a31b0
void __stdcall hs_evaluate_scenery_frames_left(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = (short)scenery_get_animation_frames_left(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_frames_left_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_scenery_frames_left, NULL, 1,
	{ _hs_type_scenery }
};

/* [192] Controls whether the unit's "living" function gives 1 while the unit is alive.
   Disabling the function makes it give zero. */
// @retail 0x2a3200
void __stdcall hs_unit_export_alive(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_alive_value_exported(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_export_alive_signature =
{
	_hs_type_void, 0, hs_unit_export_alive, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

/* [193] True fades normal camouflage in. False requests both kinds of camouflage fade out.
   The normal fade rate covers the full range in the given seconds, with a minimum of one tick.
   The hidden enemies modifier keeps normal camouflage on for enemy actors. */
// @retail 0x2a3250
void __stdcall hs_unit_fade_camouflage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_camouflage_over_time(arguments[0].long_integer, arguments[1].boolean, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_fade_camouflage_signature =
{
	_hs_type_void, 0, hs_unit_fade_camouflage, NULL, 3,
	{ _hs_type_unit, _hs_type_boolean, _hs_type_real }
};

/* [194, 195] Request the opening or closing animation on the unit and recursively on units attached by its model
   variant. */
// @retail 0x2a32a0
void __stdcall hs_unit_open(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_open(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_open_signature =
{
	_hs_type_void, 0, hs_unit_open, NULL, 1,
	{ _hs_type_unit }
};

// @retail 0x2a32e0
void __stdcall hs_unit_close(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_close(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_close_signature =
{
	_hs_type_void, 0, hs_unit_close, NULL, 1,
	{ _hs_type_unit }
};

// [196, 197] Requests the unit's death with or without a death reaction.
// Both requests wake a sleeping unit and its parents.
// The damage update clears the requests only if the model has damage information.
// Distributed clients clear them without applying them.
// @retail 0x2a3320
void __stdcall hs_unit_request_kill(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE)
		{
			s_object_common_datum *unit = (s_object_common_datum *)object_get(unit_index);
			word *flags = &unit->vitality_flags_word;
			SET_FLAG(*flags, (long)_vitality_request_death_bit, true);
			object_wake_with_parents(unit_index);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_request_kill_signature =
{
	_hs_type_void, 0, hs_unit_request_kill, NULL, 1,
	{ _hs_type_unit }
};

// @retail 0x2a3390
void __stdcall hs_unit_kill_without_reaction(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE)
		{
			s_object_common_datum *unit = (s_object_common_datum *)object_get(unit_index);
			word *flags = &unit->vitality_flags_word;
			SET_FLAG(*flags, (long)_vitality_request_silent_death_bit, true);
			object_wake_with_parents(unit_index);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_reactionless_kill_signature =
{
	_hs_type_void, 0, hs_unit_kill_without_reaction, NULL, 1,
	{ _hs_type_unit }
};

/* [198] Returns true if a living unit has a pending squad spawn, even while opening. */
// @retail 0x2a3400
void __stdcall hs_unit_is_spawning_squad(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_is_spawning_squad(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_is_spawning_squad_signature =
{
	_hs_type_boolean, 0, hs_unit_is_spawning_squad, NULL, 1,
	{ _hs_type_unit }
};

/* [199] Returns the time left in the unit's scripted base animation, less two ticks.
   It converts seconds to ticks at 30 per second before subtracting the two ticks.
   An overlay plays on top of the base animation. An overlay alone gives zero.
   The command clamps negative counts to zero before narrowing the result to a signed 16-bit value. */
// @retail 0x2a3450
void __stdcall hs_evaluate_unit_animation_time(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long ticks = real_to_long(unit_scripted_animation_get_time_left(arguments[0].long_integer) *
			k_script_ticks_per_second);
		ticks = (ticks - k_animation_end_margin_ticks > 0) ? ticks - k_animation_end_margin_ticks : 0;
		result.short_integer = (short)ticks;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_animation_time_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_unit_animation_time, NULL, 1,
	{ _hs_type_unit }
};

/* [200] Ends the scripted animation and tries to restore the unit's model graph.
   It requests the primary weapon's idle pose and tries to restore the other weapon's animation. */
// @retail 0x2a34d0
void __stdcall hs_unit_stop_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_end_scripted_animation(arguments[0].long_integer, _string_id_current);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stop_animation_signature =
{
	_hs_type_void, 0, hs_unit_stop_animation, NULL, 1,
	{ _hs_type_unit }
};

/* [201-204] Return true if a scripted animation starts, once or in a loop.
   The boolean selects blending from the previous pose. Starting relative to another object
   detaches the unit and removes it from active physics. Motion starts at the origin
   and follows the reference object's first node while it exists. */
// @retail 0x2a3520
void __stdcall hs_unit_play_animation(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long animation_name = arguments[2].long_integer;
		long graph_index = arguments[1].long_integer;
		bool interpolate = arguments[3].boolean;
		long unit_index = arguments[0].long_integer;
		result.boolean = unit_start_scripted_animation(unit_index, graph_index, animation_name, interpolate, NONE, false);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_play_animation_signature =
{
	_hs_type_boolean, 0, hs_unit_play_animation, NULL, 4,
	{ _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean }
};

// @retail 0x2a3590
void __stdcall hs_unit_loop_animation(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long animation_name = arguments[2].long_integer;
		long graph_index = arguments[1].long_integer;
		bool interpolate = arguments[3].boolean;
		long unit_index = arguments[0].long_integer;
		result.boolean = unit_start_scripted_animation(unit_index, graph_index, animation_name, interpolate, NONE, true);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_loop_animation_signature =
{
	_hs_type_boolean, 0, hs_unit_loop_animation, NULL, 4,
	{ _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean }
};

// @retail 0x2a3600
void __stdcall hs_unit_play_relative(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long reference_object_index = arguments[4].long_integer;
		bool interpolate = arguments[3].boolean;
		long animation_name = arguments[2].long_integer;
		long graph_index = arguments[1].long_integer;
		long unit_index = arguments[0].long_integer;
		result.boolean = unit_start_scripted_animation(unit_index, graph_index, animation_name,
			interpolate, reference_object_index, false);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_play_relative_signature =
{
	_hs_type_boolean, 0, hs_unit_play_relative, NULL, 5,
	{ _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean,
	  _hs_type_object }
};

// @retail 0x2a3670
void __stdcall hs_unit_loop_relative(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long reference_object_index = arguments[4].long_integer;
		bool interpolate = arguments[3].boolean;
		long animation_name = arguments[2].long_integer;
		long graph_index = arguments[1].long_integer;
		long unit_index = arguments[0].long_integer;
		result.boolean = unit_start_scripted_animation(unit_index, graph_index, animation_name,
			interpolate, reference_object_index, true);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_loop_relative_signature =
{
	_hs_type_boolean, 0, hs_unit_loop_relative, NULL, 5,
	{ _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean,
	  _hs_type_object }
};

/* [205] Reports true if every listed unit starts the animation, including when the list has no units.
   Other objects are ignored. After the first failure no further units start the animation. */
// @retail 0x2a36e0
void __stdcall hs_units_play_animation(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_list_play_scripted_animation(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].long_integer, arguments[3].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_units_play_animation_signature =
{
	_hs_type_boolean, 0, hs_units_play_animation, NULL, 4,
	{ _hs_type_object_list, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean }
};

/* [206] Starts a scripted animation and tries to seek to the requested frame on the base channel,
   even for overlays. Success means playback starts. Frames count from zero at 30 per second.
   [207] Returns true for a valid base clip in a scripted set, even if paused or frozen. */
// @retail 0x2a3740
void __stdcall hs_unit_play_from_frame(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_start_scripted_animation_at_frame(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].long_integer, arguments[3].boolean, arguments[4].short_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_start_frame_signature =
{
	_hs_type_boolean, 0, hs_unit_play_from_frame, NULL, 5,
	{ _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean,
	  _hs_type_short_integer }
};

// @retail 0x2a37a0
void __stdcall hs_unit_has_scripted_base_animation(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_has_scripted_base_animation(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_animation_playing_signature =
{
	_hs_type_boolean, 0, hs_unit_has_scripted_base_animation, NULL, 1,
	{ _hs_type_unit }
};

/* [208] Sets whether a scripted base animation holds its final pose, as decided at playback start.
   [209] Sets whether scripted base animations skip curves 18 through 20 of a sound.
   The curves of a sound move the unit's lips. unit_animation_sound_curves_blend skips these three.
   Cutscenes turn both switches on at the start and off at the end. */
// @retail 0x2a37f0
void __stdcall hs_animation_hold_final_pose(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_object_globals->holds_final_pose = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_animation_hold_end_signature =
{
	_hs_type_void, 0, hs_animation_hold_final_pose, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a3840
void __stdcall hs_filter_sound_curves(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_object_globals->filters_sound_curves = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_curve_filter_signature =
{
	_hs_type_void, 0, hs_filter_sound_curves, NULL, 1,
	{ _hs_type_boolean }
};

/* [210] Marks the unit as controlled to preserve aim, movement and buttons across ticks.
   Wandering units still supply their own movement and clear their buttons. */
// @retail 0x2a3890
void __stdcall hs_unit_set_controlled(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE)
		{
			s_unit_record *unit = (s_unit_record *)object_get(unit_index);
			dword *flags = &unit->state_flags;
			SET_FLAG(*flags, (long)_unit_controlled_bit, arguments[1].boolean);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_set_controlled_signature =
{
	_hs_type_void, 0, hs_unit_set_controlled, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

inline short unit_get_team_index(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	short result = NONE;
	if (unit)
		result = unit->team;
	return result;
}

/* [211] Returns the team index, or NONE if the object is missing or is not a unit. */
// @retail 0x2a3910
void __stdcall hs_evaluate_unit_team(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = unit_get_team_index(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_team_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_unit_team, NULL, 1,
	{ _hs_type_unit }
};

// Returns true for NONE or a unit that blocks player entry.
// Any other index must refer to a valid unit.
inline bool unit_is_player_entry_blocked(long unit_index)
{
	bool result = true;
	if (unit_index != NONE)
		result = TEST_FIELD_BIT(((s_script_unit_flags *)object_get(unit_index))->blocks_player_entry);
	return result;
}

/* [212] Disables a stationary biped's turn animation when true and allows it when false. */
// @retail 0x2a3970
void __stdcall hs_unit_disable_stationary_turn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		biped_set_stationary_turn_disabled(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stationary_turn_signature =
{
	_hs_type_void, 0, hs_unit_disable_stationary_turn, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

/* [213] Clears the unit's block on player entry when true and sets it when false.
   [214] Returns true for NONE or a blocked unit. Neither checks seat restrictions. */
// @retail 0x2a39c0
void __stdcall hs_vehicle_allow_player_entry(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		vehicle_set_player_entry_allowed(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_player_entry_signature =
{
	_hs_type_void, 0, hs_vehicle_allow_player_entry, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

// @retail 0x2a3a10
void __stdcall hs_vehicle_is_entry_blocked(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_is_player_entry_blocked(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_entry_blocked_signature =
{
	_hs_type_boolean, 0, hs_vehicle_is_entry_blocked, NULL, 1,
	{ _hs_type_unit }
};

inline bool unit_has_parent_seat(long unit_index)
{
	bool result = false;
	if (unit_index != NONE && object_get(unit_index)->seat_index != NONE)
		result = true;
	return result;
}

/* [215] Sets whether campaign hits from units outside the players' team deal zero base damage.
   The gunner's team takes precedence. Damage without a unit owner bypasses the check.
   Zero base damage does not prevent an outright kill. */
// @retail 0x2a3a80
void __stdcall hs_unit_restrict_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_only_hurt_by_player_team(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_restrict_damage_signature =
{
	_hs_type_void, 0, hs_unit_restrict_damage, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

/* [216] Requests entry into the first free, compatible seat with the given nonzero label.
   A seated unit first requests immediate exit even if no seat fits.
   Entry requires a live unit without a parent. A failed request ends the search. */
// @retail 0x2a3ad0
void __stdcall hs_unit_enter_seat(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_enter_seat_with_label(arguments[0].long_integer, arguments[1].long_integer, arguments[2].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_enter_seat_signature =
{
	_hs_type_void, 0, hs_unit_enter_seat, NULL, 3,
	{ _hs_type_unit, _hs_type_vehicle, _hs_type_string_id }
};

/* [217] Requests boarding if any seat in the current vehicle has the given nonzero label.
   The current seat determines whether and where the unit can board. */
// @retail 0x2a3b20
void __stdcall hs_unit_request_boarding(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_board_seat_of_current_vehicle(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_boarding_request_signature =
{
	_hs_type_void, 0, hs_unit_request_boarding, NULL, 2,
	{ _hs_type_unit, _hs_type_string_id }
};

/* [218, 219] Blend a channel by index (0-12) or name to full weight in one second.
   A channel is one of 13 named poses that the game adds to the unit's pose.
   NONE, indices above 12 and default or unknown names fade out all channels.
   [220] Takes a name, weight and duration in ticks at 30 per second.
   Nonpositive durations apply immediately. A default or unknown name then clears
   all weights and stores channel 255 instead of NONE. */
// @retail 0x2a3b70
void __stdcall hs_unit_select_channel(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		if (arguments[0].long_integer != NONE)
			unit_animation_channel_blend_set(arguments[0].long_integer, arguments[1].short_integer, 1.0f,
				k_default_channel_blend_seconds);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_indexed_channel_signature =
{
	_hs_type_void, 0, hs_unit_select_channel, NULL, 2,
	{ _hs_type_unit, _hs_type_short_integer }
};

// @retail 0x2a3bd0
void __stdcall hs_unit_select_named_channel(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_blend_channel_if_present(arguments[0].long_integer, arguments[1].long_integer, 1.0f,
			k_default_channel_blend_seconds);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_named_channel_signature =
{
	_hs_type_void, 0, hs_unit_select_named_channel, NULL, 2,
	{ _hs_type_unit, _hs_type_string_id }
};

// @retail 0x2a3c30
void __stdcall hs_unit_blend_named_channel(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_blend_channel_if_present(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].real_value, (real)arguments[3].short_integer * k_seconds_per_script_tick);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_blend_channel_signature =
{
	_hs_type_void, 0, hs_unit_blend_named_channel, NULL, 4,
	{ _hs_type_unit, _hs_type_string_id, _hs_type_real, _hs_type_short_integer }
};

/* [221] Sets whether the unit's eyes follow the first local player's camera.
   Enabling this requires both eye nodes. An explicit eye target takes precedence. */
// @retail 0x2a3ca0
void __stdcall hs_unit_follow_player_gaze(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_eyes_set_follow_player(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_follow_gaze_signature =
{
	_hs_type_void, 0, hs_unit_follow_player_gaze, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

/* [222] Tests whether a unit is seated by checking its parent seat index.
   [223, 224] Test whether a given unit or any listed unit occupies a matching seat.
   Search up to 64 seats on the vehicle and its variant attachments, skipping dead
   units' own seats. NONE matches any seat. */
// @retail 0x2a3ce0
void __stdcall hs_unit_is_seated(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_has_parent_seat(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_is_seated_signature =
{
	_hs_type_boolean, 0, hs_unit_is_seated, NULL, 1,
	{ _hs_type_unit }
};

// @retail 0x2a3d50
void __stdcall hs_seat_has_listed_unit(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = vehicle_seat_has_unit_from_list(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_seat_list_test_signature =
{
	_hs_type_boolean, 0, hs_seat_has_listed_unit, NULL, 3,
	{ _hs_type_vehicle, _hs_type_string_id, _hs_type_object_list }
};

// @retail 0x2a3db0
void __stdcall hs_unit_is_in_seat(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_is_in_vehicle_seat(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_seat_has_unit_signature =
{
	_hs_type_boolean, 0, hs_unit_is_in_seat, NULL, 3,
	{ _hs_type_vehicle, _hs_type_string_id, _hs_type_unit }
};

/* [225] Requests the unit's alternate camera track when true and the default when false.
   A single track serves both choices. */
// @retail 0x2a3e10
void __stdcall hs_unit_set_alternate_camera(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(arguments[0].long_integer, k_object_unit_mask);
		if (unit)
			SET_FLAG(unit->state_flags, (long)_unit_alternate_camera_bit, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_alternate_camera_signature =
{
	_hs_type_void, 0, hs_unit_set_alternate_camera, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

/* [226, 227] Ask a unit to leave its seat normally by default or in mode 0, or quickly in mode 3.
   Mode 1 clears the death request and mode 2 sets it when the ejection animation starts.
   Both leave eject_immediately uninitialized. Immediate ejection uses the old death request.
   On PC, the extra campaign partner shares the request. */
// @retail 0x2a3e90
void __stdcall hs_unit_request_exit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;

		if (unit_index != NONE)
		{
			s_slot_object_view *unit = object_get(unit_index);

			if (unit->parent_index != NONE && unit->seat_index != NONE)
				unit_request_by_type(unit_index, _unit_request_vehicle_exit);
		}
		PORT_ONLY(unit_leave_seat_by_mode(campaign_script_partner(unit_index), _seat_exit_normal);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_request_exit_signature =
{
	_hs_type_void, 0, hs_unit_request_exit, NULL, 1,
	{ _hs_type_unit }
};

// @retail 0x2a3f10
void __stdcall hs_unit_exit_by_mode(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_leave_seat_by_mode(arguments[0].long_integer, arguments[1].short_integer);
		PORT_ONLY(unit_leave_seat_by_mode(campaign_script_partner(arguments[0].long_integer), arguments[1].short_integer);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_exit_mode_signature =
{
	_hs_type_void, 0, hs_unit_exit_by_mode, NULL, 2,
	{ _hs_type_unit, _hs_type_short_integer }
};

/* [228, 229] Set body and shield limits for a unit or object list, skipping depleted bodies.
   Positive limits fill the meters. Other limits empty them. */
// @retail 0x2a3f60
void __stdcall hs_unit_set_health_limits(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real maximum_shield_vitality = arguments[2].real_value;
		real maximum_body_vitality = arguments[1].real_value;
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE && !TEST_FIELD_BIT(((s_object_common_datum *)object_get(unit_index))->body_depleted))
			object_set_vitality_limits(unit_index, &maximum_body_vitality, &maximum_shield_vitality);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_health_limits_signature =
{
	_hs_type_void, 0, hs_unit_set_health_limits, NULL, 3,
	{ _hs_type_unit, _hs_type_real, _hs_type_real }
};

// @retail 0x2a3ff0
void __stdcall hs_objects_set_health_limits(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_health_limits(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_health_limits_signature =
{
	_hs_type_void, 0, hs_objects_set_health_limits, NULL, 3,
	{ _hs_type_object_list, _hs_type_real, _hs_type_real }
};

/* [230, 231] Set body and shield vitality for a unit or object list in the same units as their maximums.
   Skip objects with depleted bodies. Store fractions capped at one, or zero for nonpositive limits.
   A drop from a positive value to zero or below marks the meter depleted.
   Body depletion also marks the shield depleted without clearing its stored vitality
   and marks the object dead or destroyed. */
// @retail 0x2a4040
void __stdcall hs_unit_set_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_health_and_shield(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_set_vitality_signature =
{
	_hs_type_void, 0, hs_unit_set_vitality, NULL, 3,
	{ _hs_type_unit, _hs_type_real, _hs_type_real }
};

// @retail 0x2a4090
void __stdcall hs_objects_set_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_health_and_shield(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_set_vitality_signature =
{
	_hs_type_void, 0, hs_objects_set_vitality, NULL, 3,
	{ _hs_type_object_list, _hs_type_real, _hs_type_real }
};

/* [232, 233] Request vehicle entry or normal exit and return the number of accepted requests.
   The seat mapping names a range of the scenario's seat filters. Each filter allows some seats
   of one unit definition. The first filter for a seat's owner decides, and NONE allows all seats.
   The search covers up to 64 seats on the vehicle and its variant attachments.
   Loading skips dead vehicles and can unseat a rider even if entry fails. */
// @retail 0x2a40e0
void __stdcall hs_vehicle_load_units(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = vehicle_load_units_from_list(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].long_integer);
		PORT_ONLY(campaign_players_wait_for_riders(result.short_integer, arguments[2].long_integer);)
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_load_units_signature =
{
	_hs_type_short_integer, 0, hs_vehicle_load_units, NULL, 3,
	{ _hs_type_object, _hs_type_unit_seat_mapping, _hs_type_object_list }
};

// @retail 0x2a4140
void __stdcall hs_vehicle_unload_units(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = vehicle_unload_riders(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_unload_units_signature =
{
	_hs_type_short_integer, 0, hs_vehicle_unload_units, NULL, 2,
	{ _hs_type_object, _hs_type_unit_seat_mapping }
};

/* [234] Stores the requested animation mode by name in the unit's animation control block. */
// @retail 0x2a41a0
void __stdcall hs_unit_set_animation_mode(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE)
		{
			s_animated_unit *unit = (s_animated_unit *)object_get(unit_index);
			// The animation block starts at a byte offset from the unit.
			UNIT_ANIMATION_CONTROL(unit)->next_mode = arguments[1].long_integer;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_animation_mode_signature =
{
	_hs_type_void, 0, hs_unit_set_animation_mode, NULL, 2,
	{ _hs_type_unit, _hs_type_string_id }
};

inline long unit_get_driver_index(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	long result = NONE;
	if (unit)
		result = unit->driver_index;
	return result;
}

/* [235] Requests a melee strike from the first assigned local player's unit, if any. */
// @retail 0x2a4210
void __stdcall hs_player_force_melee(short function_index, long thread_index, bool initialize)
{
	local_player_force_melee();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_force_melee_signature =
{
	_hs_type_void, 0, hs_player_force_melee, NULL, 0
};

/* [236] Returns a new list of direct riders, or NONE if the unit or a free list is missing.
   [237, 238] Return the driver or gunner's unit, or NONE. */
// @retail 0x2a4230
void __stdcall hs_evaluate_vehicle_riders(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, object_list_new_from_riders(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_vehicle_riders_signature =
{
	_hs_type_object_list, 0, hs_evaluate_vehicle_riders, NULL, 1,
	{ _hs_type_unit }
};

// @retail 0x2a4270
void __stdcall hs_evaluate_vehicle_driver(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, unit_get_driver_index(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_vehicle_driver_signature =
{
	_hs_type_unit, 0, hs_evaluate_vehicle_driver, NULL, 1,
	{ _hs_type_unit }
};

inline long unit_get_gunner_index(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	long result = NONE;
	if (unit)
		result = unit->gunner_index;
	return result;
}

// @retail 0x2a42c0
void __stdcall hs_evaluate_vehicle_gunner(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, unit_get_gunner_index(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_vehicle_gunner_signature =
{
	_hs_type_unit, 0, hs_evaluate_vehicle_gunner, NULL, 1,
	{ _hs_type_unit }
};

inline short unit_count_all_grenades(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	short result = 0;
	if (unit)
		result = unit->grenade_counts[0] + unit->grenade_counts[1];
	return result;
}

/* [241] Adds the counts of both grenade types and returns zero for a missing unit. */
// @retail 0x2a4310
void __stdcall hs_evaluate_grenade_count(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = unit_count_all_grenades(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_grenade_count_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_grenade_count, NULL, 1,
	{ _hs_type_unit }
};

/* [243] Reports whether either weapon in hand matches the given definition.
   Entry 242 checks all four inventory slots. */
// @retail 0x2a43e0
void __stdcall hs_unit_has_weapon_equipped(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = unit_is_holding_weapon_type(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_weapon_equipped_signature =
{
	_hs_type_boolean, 0, hs_unit_has_weapon_equipped, NULL, 2,
	{ _hs_type_unit, _hs_type_object_definition }
};

/* [244, 245] Request the lowered or raised weapon pose. Lowering favors the second
   aiming pose and raising the first. A lone pose gets full aiming weight.
   Duration uses ticks at 30 per second, capped at 127 game ticks.
   Rounding to one game tick or less leaves the weapon raised. */
// @retail 0x2a4440
void __stdcall hs_unit_lower_weapon(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_aim_lower_weapon(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_lower_weapon_signature =
{
	_hs_type_void, 0, hs_unit_lower_weapon, NULL, 2,
	{ _hs_type_unit, _hs_type_short_integer }
};

// @retail 0x2a4490
void __stdcall hs_unit_raise_weapon(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_aim_raise_weapon(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_raise_weapon_signature =
{
	_hs_type_void, 0, hs_unit_raise_weapon, NULL, 2,
	{ _hs_type_unit, _hs_type_short_integer }
};

/* [247] Marks units so weapons, equipment and grenades disappear when dropped.
   This call cannot clear the mark. */
// @retail 0x2a44e0
void __stdcall hs_units_delete_dropped_items(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_list_set_delete_dropped_items(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_units_delete_drops_signature =
{
	_hs_type_void, 0, hs_units_delete_dropped_items, NULL, 1,
	{ _hs_type_object_list }
};

/* [248] Disables or restores hit reaction animations and the push from damage
   for the listed units. Shield drain can still stun a biped. */
// @retail 0x2a4520
void __stdcall hs_units_disable_hit_reactions(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_list_set_hit_reactions_disabled(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_units_hit_reactions_signature =
{
	_hs_type_void, 0, hs_units_disable_hit_reactions, NULL, 2,
	{ _hs_type_object_list, _hs_type_boolean }
};

// [249] Stops a unit when the argument is true and releases it when false.
// Both settings clear its linear velocity. A biped also stops counting as airborne.
// On PC, the extra campaign partner shares the change.
// @retail 0x2a4570
void __stdcall hs_unit_set_motion_stopped(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_motion_stopped(arguments[0].long_integer, arguments[1].boolean);
		PORT_ONLY(unit_set_motion_stopped(campaign_script_partner(arguments[0].long_integer), arguments[1].boolean);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stop_motion_signature =
{
	_hs_type_void, 0, hs_unit_set_motion_stopped, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

/* [250] Applies a starting profile to a unit and, on PC, its extra campaign partner.
   The first boolean removes weapons, fills both vitality meters and clears grenades first.
   The second marks new weapons for campaign cleanup when dropped. */
// @retail 0x2a45c0
void __stdcall hs_unit_apply_starting_profile(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_apply_starting_profile(arguments[0].long_integer, arguments[1].short_integer, arguments[2].boolean,
			arguments[3].boolean);
		PORT_ONLY(unit_apply_starting_profile(campaign_script_partner(arguments[0].long_integer),
			arguments[1].short_integer, arguments[2].boolean, arguments[3].boolean);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_starting_profile_signature =
{
	_hs_type_void, 0, hs_unit_apply_starting_profile, NULL, 4,
	{ _hs_type_unit, _hs_type_starting_profile, _hs_type_boolean, _hs_type_boolean }
};

/* [251] Holds down a trigger by index or restores normal input.
   The held trigger has no effect while firing is blocked.
   [252] Enables or zeros the firing, charge and heat signal on all weapon models.
   Actual charge stays unchanged. */
// @retail 0x2a4610
void __stdcall hs_weapon_force_trigger(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weapon_trigger_set_forced_down(arguments[0].long_integer, arguments[1].long_integer, arguments[2].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weapon_force_trigger_signature =
{
	_hs_type_void, 0, hs_weapon_force_trigger, NULL, 3,
	{ _hs_type_weapon, _hs_type_long_integer, _hs_type_boolean }
};

// @retail 0x2a4660
void __stdcall hs_weapon_enable_output(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		// The store uses bool so the compiler inverts the argument as a bool to match the original's code.
		*(bool *)&g_object_globals->weapon_output_disabled = !arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weapon_enable_output_signature =
{
	_hs_type_void, 0, hs_weapon_enable_output, NULL, 1,
	{ _hs_type_boolean }
};

// [253] Sets or clears a machine's lock override. Other devices ignore the request.
// The override zeros the locked signal on machines with a position group.
// @retail 0x2a46b0
void __stdcall hs_machine_override_lock_output(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long device_index = arguments[0].long_integer;
		if (device_index != NONE)
		{
			s_script_device *device = (s_script_device *)object_try_get(device_index, k_object_machine_flag);
			if (device)
				SET_FLAG(device->machine_flags, (long)_machine_override_lock_bit, arguments[1].boolean);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_machine_lock_override_signature =
{
	_hs_type_void, 0, hs_machine_override_lock_output, NULL, 2,
	{ _hs_type_device, _hs_type_boolean }
};

// Returns a valid device's power, or zero for NONE.
inline real device_get_power_or_zero(long device_index)
{
	real result = 0.0f;
	if (device_index != NONE)
		result = ((s_script_device *)object_get(device_index))->power;
	return result;
}

/* [254, 255] Set a valid device's power immediately or read it.
   The power group gets the same request but clamps it to 0-1.
   NONE ignores changes and reads as zero. */
// @retail 0x2a4730
void __stdcall hs_device_change_power(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_switch_power(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_change_power_signature =
{
	_hs_type_void, 0, hs_device_change_power, NULL, 2,
	{ _hs_type_device, _hs_type_real }
};

// @retail 0x2a4780
void __stdcall hs_evaluate_device_power(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = device_get_power_or_zero(arguments[0].long_integer);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_device_get_power_signature =
{
	_hs_type_real, 0, hs_evaluate_device_power, NULL, 1,
	{ _hs_type_device }
};

// Returns a valid device's position, or zero for NONE.
inline real device_get_position_or_zero(long device_index)
{
	real result = 0.0f;
	if (device_index != NONE)
		result = ((s_script_device *)object_get(device_index))->position;
	return result;
}

/* [256-258] Request a device position and report true if the position group's value changes,
   read the current position or set it immediately.
   An immediate change sets position or power wherever the group controls it. */
// @retail 0x2a47f0
void __stdcall hs_device_request_position(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = device_request_position(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_device_request_position_signature =
{
	_hs_type_boolean, 0, hs_device_request_position, NULL, 2,
	{ _hs_type_device, _hs_type_real }
};

// @retail 0x2a4850
void __stdcall hs_evaluate_device_position(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = device_get_position_or_zero(arguments[0].long_integer);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_device_get_position_signature =
{
	_hs_type_real, 0, hs_evaluate_device_position, NULL, 1,
	{ _hs_type_device }
};

inline real device_group_get(long device_group_index)
{
	return ((s_device_group *)g_device_groups.groups->data)[device_group_index & k_record_pool_index_mask].value;
}

// @retail 0x2a48c0
void __stdcall hs_device_snap_position(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_snap_position(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_snap_position_signature =
{
	_hs_type_void, 0, hs_device_snap_position, NULL, 2,
	{ _hs_type_device, _hs_type_real }
};

/* [259-261] Read a device group's target, request a change or set it immediately.
   Both setters clamp to 0-1. The request ignores its device argument and returns
   true if the group accepts a different target. */
// @retail 0x2a4910
void __stdcall hs_evaluate_device_group_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = device_group_get(arguments[0].long_integer);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_value_signature =
{
	_hs_type_real, 0, hs_evaluate_device_group_value, NULL, 1,
	{ _hs_type_device_group }
};

// @retail 0x2a4970
void __stdcall hs_device_group_request_value(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = device_group_request_value(arguments[1].long_integer, arguments[2].real_value);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_request_signature =
{
	_hs_type_boolean, 0, hs_device_group_request_value, NULL, 3,
	{ _hs_type_device, _hs_type_device_group, _hs_type_real }
};

// @retail 0x2a49d0
void __stdcall hs_device_group_snap(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_group_snap_value(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_snap_signature =
{
	_hs_type_void, 0, hs_device_group_snap, NULL, 2,
	{ _hs_type_device_group, _hs_type_real }
};

/* [262-264] Switch one-sided opening, automatic opening and automatic closing independently.
   Only a fully closed door checks the side for automatic opening. */
// @retail 0x2a4a20
void __stdcall hs_machine_set_one_sided(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_script_device *device = (s_script_device *)object_try_get(arguments[0].long_integer, k_object_machine_flag);
		if (device)
			SET_FLAG(device->machine_flags, (long)_machine_one_sided_bit, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_machine_one_sided_signature =
{
	_hs_type_void, 0, hs_machine_set_one_sided, NULL, 2,
	{ _hs_type_device, _hs_type_boolean }
};

// @retail 0x2a4aa0
void __stdcall hs_door_enable_auto_open(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		machine_door_set_automatic_opening(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_door_auto_open_signature =
{
	_hs_type_void, 0, hs_door_enable_auto_open, NULL, 2,
	{ _hs_type_device, _hs_type_boolean }
};

// @retail 0x2a4af0
void __stdcall hs_door_enable_auto_close(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		machine_door_set_automatic_closing(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_door_auto_close_signature =
{
	_hs_type_void, 0, hs_door_enable_auto_close, NULL, 2,
	{ _hs_type_device, _hs_type_boolean }
};

/* [265] Sets whether the group can accept only one change request. Immediate changes bypass the limit.
   This also clears the change history and wakes its devices. */
// @retail 0x2a4b40
void __stdcall hs_device_group_limit_changes(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_group_set_single_change(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_limit_signature =
{
	_hs_type_void, 0, hs_device_group_limit_changes, NULL, 2,
	{ _hs_type_device_group, _hs_type_boolean }
};

/* [266, 267] Return true if the named animation or overlay starts on the position or power channel.
   Both require animation state. Position also requires a render model and takes blend time in seconds.
   Failed playback ends scripted motion on that channel and tries the default, still returning false. */
// @retail 0x2a4b90
void __stdcall hs_device_select_position_animation(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = device_change_position_animation(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].real_value);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_device_position_animation_signature =
{
	_hs_type_boolean, 0, hs_device_select_position_animation, NULL, 3,
	{ _hs_type_device, _hs_type_string_id, _hs_type_real }
};

// @retail 0x2a4bf0
void __stdcall hs_device_select_power_animation(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = device_change_power_animation(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_device_power_animation_signature =
{
	_hs_type_boolean, 0, hs_device_select_power_animation, NULL, 2,
	{ _hs_type_device, _hs_type_string_id }
};

/* [268, 269] Start moving the device's position or power toward a target.
   Both channels take a duration and times to speed up and slow down.
   Position can keep its current velocity. Each channel needs a selected animation. */
// @retail 0x2a4c50
void __stdcall hs_device_animate_position(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_position_motion_start(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value,
			arguments[3].real_value, arguments[4].real_value, arguments[5].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_animate_position_signature =
{
	_hs_type_void, 0, hs_device_animate_position, NULL, 6,
	{ _hs_type_device, _hs_type_real, _hs_type_real, _hs_type_real,
	  _hs_type_real, _hs_type_boolean }
};

// @retail 0x2a4cb0
void __stdcall hs_device_animate_power(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_power_motion_start(arguments[0].long_integer, arguments[1].real_value,
			arguments[2].real_value, arguments[3].real_value, arguments[4].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_animate_power_signature =
{
	_hs_type_void, 0, hs_device_animate_power, NULL, 5,
	{ _hs_type_device, _hs_type_real, _hs_type_real, _hs_type_real,
	  _hs_type_real }
};

/* [278-280] Scripts can suspend and resume AI,
   check whether it is enabled and separately allow grenade use. */
// @retail 0x2a4d00
void __stdcall hs_ai_set_enabled(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_ai_shared_state->enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_enabled_signature =
{
	_hs_type_void, 0, hs_ai_set_enabled, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a4d40
void __stdcall hs_ai_is_enabled(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = g_ai_shared_state->enabled;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_ai_is_enabled_signature =
{
	_hs_type_boolean, 0, hs_ai_is_enabled, NULL, 0
};

// @retail 0x2a4d70
void __stdcall hs_ai_allow_grenades(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_ai_shared_state->grenades_enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_allow_grenades_signature =
{
	_hs_type_void, 0, hs_ai_allow_grenades, NULL, 1,
	{ _hs_type_boolean }
};

/* [281] Sets whether AI characters may speak.
   Cutscenes disable speech at the start and always enable it at the end. */
// @retail 0x2a4dc0
void __stdcall hs_ai_allow_vocalizations(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_ai_shared_state->vocalizations_enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_allow_vocalizations_signature =
{
	_hs_type_void, 0, hs_ai_allow_vocalizations, NULL, 1,
	{ _hs_type_boolean }
};

/* Disbands an alliance between two teams in campaign. Both teams must be specified. */
inline void allegiance_remove(short team_a, short team_b)
{
	if (team_a != NONE && team_b != NONE)
		game_allegiance_disband_team_alliance(team_a, team_b);
}

/* Returns the first selected actor's unit index, or NONE if the actor or unit is missing. */
inline long ai_get_unit(long ai_index)
{
	long unit_index = NONE;
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		s_actor_datum *actor = ai_actor_iterator_next(&iterator);
		if (actor)
			unit_index = actor->unit_index;
	}
	return unit_index;
}

/* [284, 285] Return the first selected actor's unit as an object or unit.
   An empty selection or a unitless actor, such as a swarm actor, gives NONE. */
// @retail 0x2a4e10
void __stdcall hs_evaluate_ai_unit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, ai_get_unit(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_ai_get_object_signature =
{
	_hs_type_object, 0, hs_evaluate_ai_unit, NULL, 1,
	{ _hs_type_ai }
};
extern s_hs_builtin_signature const g_hs_ai_get_unit_signature =
{
	_hs_type_unit, 0, hs_evaluate_ai_unit, NULL, 1,
	{ _hs_type_ai }
};

/* [286-289] Replace or remove the AI controller (actor) of a unit or each unit in a list.
   Attachment requires active AI and a squad with a character definition.
   Failed creation preserves the old actor. Failed placement loses both actors. */
// @retail 0x2a4e80
void __stdcall hs_ai_attach_unit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_attach_unit_to_squad(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_attach_unit_signature =
{
	_hs_type_void, 0, hs_ai_attach_unit, NULL, 2,
	{ _hs_type_unit, _hs_type_ai }
};

// @retail 0x2a4ed0
void __stdcall hs_ai_attach_list(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_attach_list_to_squad(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_attach_list_signature =
{
	_hs_type_void, 0, hs_ai_attach_list, NULL, 2,
	{ _hs_type_object_list, _hs_type_ai }
};

// @retail 0x2a4f20
void __stdcall hs_ai_detach_unit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE)
		{
			s_slot_object_view *unit = object_get(unit_index);
			if (unit->actor_index != NONE)
				actor_release_and_unlink(unit->actor_index, false);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_detach_unit_signature =
{
	_hs_type_void, 0, hs_ai_detach_unit, NULL, 1,
	{ _hs_type_unit }
};

// @retail 0x2a4f90
void __stdcall hs_ai_detach_list(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_detach_list_actors(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_detach_list_signature =
{
	_hs_type_void, 0, hs_ai_detach_list, NULL, 1,
	{ _hs_type_object_list }
};

/* [290] Requests an actor, a vehicle or both at a starting location.
   For a squad or squad group, each squad requests its spawn count for the current difficulty.
   A request can fail and spawn nothing. */
// @retail 0x2a4fd0
void __stdcall hs_ai_spawn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_spawn_selection(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_signature =
{
	_hs_type_void, 0, hs_ai_spawn, NULL, 1,
	{ _hs_type_ai }
};

/* [291] Requests new members for a squad only if the count is positive.
   Every index except NONE still becomes the last spawn selection. */
// @retail 0x2a5010
void __stdcall hs_ai_spawn_counted(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short actor_count = arguments[1].short_integer;
		long ai_index = arguments[0].long_integer;
		if (ai_index != NONE)
		{
			if (!(ai_index & k_ai_type_high_bits) && actor_count > 0)
				squad_spawn(actor_count, (short)ai_index, NONE, false, true);
			g_ai_shared_state->last_spawn_selection = ai_index;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_counted_signature =
{
	_hs_type_void, 0, hs_ai_spawn_counted, NULL, 2,
	{ _hs_type_ai, _hs_type_short_integer }
};

/* [292] Spawns each selected squad, then tries to load its vehicles and actors, in that order,
   aboard the second squad's vehicles. Existing members also board. */
// @retail 0x2a5080
void __stdcall hs_ai_spawn_aboard(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_spawn_aboard_transports(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_aboard_signature =
{
	_hs_type_void, 0, hs_ai_spawn_aboard, NULL, 2,
	{ _hs_type_ai, _hs_type_ai }
};

/* [293, 294] Set script death protection or test whether every selected unit and swarm
   creature has script or model protection and body vitality at or below 0.0002.
   An empty selection passes. */
// @retail 0x2a50d0
void __stdcall hs_ai_prevent_death(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_death_prevention(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_prevent_death_signature =
{
	_hs_type_void, 0, hs_ai_prevent_death, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

// @retail 0x2a5120
void __stdcall hs_ai_is_at_vitality_floor(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_is_at_vitality_floor(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_vitality_floor_signature =
{
	_hs_type_boolean, 0, hs_ai_is_at_vitality_floor, NULL, 1,
	{ _hs_type_ai }
};

/* [295, 296] Request death for selected units and swarm creatures on the next damage update.
   The second suppresses damage reactions. Distributed clients discard both requests. */
// @retail 0x2a5170
void __stdcall hs_ai_kill(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_kill_selected_actors(arguments[0].long_integer, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_kill_signature =
{
	_hs_type_void, 0, hs_ai_kill, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a51c0
void __stdcall hs_ai_kill_without_reaction(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_kill_selected_actors(arguments[0].long_integer, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reactionless_kill_signature =
{
	_hs_type_void, 0, hs_ai_kill_without_reaction, NULL, 1,
	{ _hs_type_ai }
};

/* [297] Erases selected actors and requests deletion of squad vehicles unrelated to players.
   Removal of the updating actor waits.
   [298] Erases all actors, including unassigned ones, while AI is active.
   [299] Allows or prevents cleanup. A group with no recorded player contact can qualify at once.
   Otherwise, more than 10 seconds must pass since its last contact.
   Awake actors stay if visible to a player or less than 15 units from one. */
// @retail 0x2a5210
void __stdcall hs_ai_erase(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_erase_selection(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_erase_signature =
{
	_hs_type_void, 0, hs_ai_erase, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a5250
void __stdcall hs_ai_erase_all(short function_index, long thread_index, bool initialize)
{
	ai_remove_squad_actors(NONE, false);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_ai_erase_all_signature =
{
	_hs_type_void, 0, hs_ai_erase_all, NULL, 0
};

// @retail 0x2a5270
void __stdcall hs_ai_allow_cleanup(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_cleanup_eligibility(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_allow_cleanup_signature =
{
	_hs_type_void, 0, hs_ai_allow_cleanup, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

/* [302] Disables or restores hearing for squads or squad groups while AI is active. */
// @retail 0x2a52c0
void __stdcall hs_ai_set_deaf(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_suppress_squad_hearing(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_deaf_signature =
{
	_hs_type_void, 0, hs_ai_set_deaf, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

/* [303] Sets or clears blindness for squads or one actor. Either flag blocks sight.
   Squad changes require active AI. */
// @retail 0x2a5310
void __stdcall hs_ai_set_blindness(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_blindness(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_blindness_signature =
{
	_hs_type_void, 0, hs_ai_set_blindness, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

/* [304, 305] Boost detection of actors or an object for five seconds. The boost reaches only
   observers that already keep a reference to the target, their own record of what they know about it.
   Revealing an object requires a squad of observers. */
// @retail 0x2a5360
void __stdcall hs_ai_reveal_actors(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_reveal_target_actors(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reveal_actors_signature =
{
	_hs_type_void, 0, hs_ai_reveal_actors, NULL, 2,
	{ _hs_type_ai, _hs_type_ai }
};

// @retail 0x2a53b0
void __stdcall hs_ai_reveal_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_reveal_object_to_squad(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reveal_object_signature =
{
	_hs_type_void, 0, hs_ai_reveal_object, NULL, 2,
	{ _hs_type_ai, _hs_type_object }
};

/* [306, 307] These switches control active camouflage and
   whether actors may approach their targets at close range. */
// @retail 0x2a5400
void __stdcall hs_ai_set_camouflage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_active_camouflage(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_camouflage_signature =
{
	_hs_type_void, 0, hs_ai_set_camouflage, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

// @retail 0x2a5450
void __stdcall hs_ai_allow_close_approach(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_close_approach(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_close_approach_signature =
{
	_hs_type_void, 0, hs_ai_allow_close_approach, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

/* [308] Transfers actors and vehicles to a squad. The top two bits of
   a squad reference are zero and the low 16 bits hold the squad index. */
// @retail 0x2a54a0
void __stdcall hs_ai_transfer_squad(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long destination_ai_index = arguments[1].long_integer;
		if (!(destination_ai_index & k_ai_type_high_bits))
			ai_transfer_to_squad(arguments[0].long_integer, destination_ai_index & k_ai_index_value_mask);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_transfer_squad_signature =
{
	_hs_type_void, 0, hs_ai_transfer_squad, NULL, 2,
	{ _hs_type_ai, _hs_type_ai }
};

/* [309, 310] Create, renew or disband a campaign alliance. Specify both teams.
   The player's team can break it at five incident points.
   An act adds one or three points or subtracts one. Incidents expire. */
// @retail 0x2a54f0
void __stdcall hs_ai_create_alliance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_create_team_alliance(arguments[0].short_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_create_alliance_signature =
{
	_hs_type_void, 0, hs_ai_create_alliance, NULL, 2,
	{ _hs_type_team, _hs_type_team }
};

// @retail 0x2a5540
void __stdcall hs_ai_remove_alliance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		allegiance_remove(arguments[0].short_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_remove_alliance_signature =
{
	_hs_type_void, 0, hs_ai_remove_alliance, NULL, 2,
	{ _hs_type_team, _hs_type_team }
};

/* [311, 312] Suspends or restores AI control for selected actors or listed units and their immediate unit children. */
// @retail 0x2a55a0
void __stdcall hs_ai_disable_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_actors_braindead(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_actor_control_signature =
{
	_hs_type_void, 0, hs_ai_disable_control, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

// @retail 0x2a55f0
void __stdcall hs_ai_disable_list_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_list_braindead(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_list_control_signature =
{
	_hs_type_void, 0, hs_ai_disable_list_control, NULL, 2,
	{ _hs_type_object_list, _hs_type_boolean }
};

/* [313, 314] A script can make the AI ignore a list of units or give them higher priority as targets. */
// @retail 0x2a5640
void __stdcall hs_ai_ignore_units(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_units_ignored(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_ignore_units_signature =
{
	_hs_type_void, 0, hs_ai_ignore_units, NULL, 2,
	{ _hs_type_object_list, _hs_type_boolean }
};

// @retail 0x2a5690
void __stdcall hs_ai_boost_target_priority(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_target_priority_bonus(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_target_priority_signature =
{
	_hs_type_void, 0, hs_ai_boost_target_priority, NULL, 2,
	{ _hs_type_object_list, _hs_type_boolean }
};

/* [315] Detaches units whose actors cannot activate from their parents and moves each to
   the nearest unused squad starting location. Squads reuse locations when none are free. */
// @retail 0x2a56e0
void __stdcall hs_ai_relocate_disabled(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_relocate_disabled_units(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_relocate_disabled_signature =
{
	_hs_type_void, 0, hs_ai_relocate_disabled, NULL, 1,
	{ _hs_type_ai }
};

/* [316] Restores health and shields. If the current grenade type's count falls short of a
   random allowance, the unit gets the difference in grenades of the character's type
   and selects that type for both the current and next grenade. */
// @retail 0x2a5720
void __stdcall hs_ai_replenish(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_restore_vitality_and_grenades(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_replenish_signature =
{
	_hs_type_void, 0, hs_ai_replenish, NULL, 1,
	{ _hs_type_ai }
};

/* [317] Sets whether squads stay awake outside visible clusters of the loaded level section.
   Requires active AI. */
// @retail 0x2a5760
void __stdcall hs_ai_keep_active(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_squads_set_always_active(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_keep_active_signature =
{
	_hs_type_void, 0, hs_ai_keep_active, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

// [318] Sets or clears unassigned_actor_flag only if the unit's actor is unassigned.
// Leaving the unassigned list clears this setting.
// @retail 0x2a57b0
void __stdcall hs_ai_set_unassigned_actor_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_unassigned_actor_flag(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_unassigned_actor_flag_signature =
{
	_hs_type_void, 0, hs_ai_set_unassigned_actor_flag, NULL, 2,
	{ _hs_type_unit, _hs_type_boolean }
};

/* [321] Enables aggressive pursuit for the selected actors when the argument is true and disables it when false. */
// @retail 0x2a5800
void __stdcall hs_ai_enable_pursuit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_aggressive_pursuit(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_enable_pursuit_signature =
{
	_hs_type_void, 0, hs_ai_enable_pursuit, NULL, 2,
	{ _hs_type_ai, _hs_type_boolean }
};

/* [322] Changes the team of whole squads and, while AI is active, their actors,
   units and swarms. Requires a team and a squad or squad group. */
// @retail 0x2a5850
void __stdcall hs_ai_set_team(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_squad_team(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_team_signature =
{
	_hs_type_void, 0, hs_ai_set_team, NULL, 2,
	{ _hs_type_ai, _hs_type_team }
};

/* [324] Evaluates the AI argument and always returns false. */
// @retail 0x2a58a0
void __stdcall hs_ai_query_return_false(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = false;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_query_return_false_signature =
{
	_hs_type_boolean, 0, hs_ai_query_return_false, NULL, 1,
	{ _hs_type_ai }
};

/* [325, 326] Count combatants or all units. Stored squad counts include individual swarm creatures.
   A single actor counts as a combatant only in combat and needs a unit for the population count.
   An unmatched starting location gives zero. */
// @retail 0x2a58f0
void __stdcall hs_evaluate_ai_combatants(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = ai_get_combatant_count(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_combatants_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_ai_combatants, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a5940
void __stdcall hs_evaluate_ai_population(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = (short)ai_get_population_statistics(arguments[0].long_integer, _population_all_units,
			NULL, NULL);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_population_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_ai_population, NULL, 1,
	{ _hs_type_ai }
};

/* [327, 328] Return the number of units per actor or average vitality per actor. Both give zero for no actors.
   A swarm counts as one actor with one unit per creature. Vitality is the fraction
   of body health or swarm members remaining. A directly selected actor needs a unit. */
// @retail 0x2a59a0
void __stdcall hs_ai_units_per_actor(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long actor_count;
		real result = 0.0f;
		long count = ai_get_population_statistics(arguments[0].long_integer, _population_all_units, &actor_count, NULL);
		if (actor_count > 0)
			result = (real)count / (real)actor_count;
		hs_return_real(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_units_per_actor_signature =
{
	_hs_type_real, 0, hs_ai_units_per_actor, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a5a10
void __stdcall hs_evaluate_ai_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real vitality = 0.0f;
		ai_get_population_statistics(arguments[0].long_integer, _population_all_units, NULL, &vitality);
		hs_return_real(thread_index, vitality);
	}
}

extern s_hs_builtin_signature const g_hs_ai_vitality_signature =
{
	_hs_type_real, 0, hs_evaluate_ai_vitality, NULL, 1,
	{ _hs_type_ai }
};

/* [329, 330] Count swarm creatures or other units in squads.
   A single actor must have a unit and counts as one either way.
   An unmatched starting location gives zero. */
// @retail 0x2a5a70
void __stdcall hs_ai_count_swarm_creatures(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = (short)ai_get_population_statistics(arguments[0].long_integer,
			_population_swarm_creatures, NULL, NULL);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_swarm_count_signature =
{
	_hs_type_short_integer, 0, hs_ai_count_swarm_creatures, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a5ad0
void __stdcall hs_ai_count_nonswarm_units(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = (short)ai_get_population_statistics(arguments[0].long_integer, _population_nonswarm_units,
			NULL, NULL);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_nonswarm_count_signature =
{
	_hs_type_short_integer, 0, hs_ai_count_nonswarm_units, NULL, 1,
	{ _hs_type_ai }
};

/* Returns true if the teams still have an alliance but have become hostile. A missing team gives false. */
inline bool allegiance_broken(short team_a, short team_b)
{
	bool result = false;
	if (team_a != NONE && team_b != NONE)
		result = game_has_team_alliance(team_a, team_b) && game_is_team_hostile(team_a, team_b);
	return result;
}

/* [331] Lists selected actors' units and swarm creatures. NONE or no free list gives NONE.
   Failed reference allocations still count toward the list size. */
// @retail 0x2a5b30
void __stdcall hs_evaluate_ai_objects(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, ai_build_object_list(arguments[0].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_ai_objects_signature =
{
	_hs_type_object_list, 0, hs_evaluate_ai_objects, NULL, 1,
	{ _hs_type_ai }
};

/* [332] Reports true when the teams still have an alliance but have become hostile.
   A missing team or a disbanded alliance gives false. */
// @retail 0x2a5b70
void __stdcall hs_alliance_is_broken(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = allegiance_broken(arguments[0].short_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_alliance_is_broken_signature =
{
	_hs_type_boolean, 0, hs_alliance_is_broken, NULL, 2,
	{ _hs_type_team, _hs_type_team }
};

/* [333] Assigns scenario orders to a squad. Every other reference is taken as a squad group. */
// @retail 0x2a5c10
void __stdcall hs_ai_assign_orders(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_assign_orders(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_assign_orders_signature =
{
	_hs_type_void, 0, hs_ai_assign_orders, NULL, 2,
	{ _hs_type_ai, _hs_type_ai_orders }
};

/* [334] Adds the spawn counts of all squads in the selection. */
// @retail 0x2a5c60
void __stdcall hs_ai_spawn_count(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = ai_get_spawn_count(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_count_signature =
{
	_hs_type_short_integer, 0, hs_ai_spawn_count, NULL, 1,
	{ _hs_type_ai }
};

/* [335] Returns an AI reference to the controlling actor.
   Starting location 999 of squad 999 stands for no actor. */
// @retail 0x2a5cb0
void __stdcall hs_ai_from_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, ai_get_unit_actor_reference(arguments[0].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_ai_from_object_signature =
{
	_hs_type_ai, 0, hs_ai_from_object, NULL, 1,
	{ _hs_type_object }
};

/* [336] Reports whether the named trigger is true for the given squad or squad group.
   A missing trigger gives false. */
// @retail 0x2a5cf0
void __stdcall hs_ai_is_trigger_true(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_named_trigger_is_true(arguments[0].string, arguments[1].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_trigger_test_signature =
{
	_hs_type_boolean, 0, hs_ai_is_trigger_true, NULL, 2,
	{ _hs_type_string, _hs_type_ai }
};

/* [337, 722] Both queries always return false. */
// @retail 0x2a5d50
void __stdcall hs_return_constant_false(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = false;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_constant_false_signature =
{
	_hs_type_boolean, 0, hs_return_constant_false, NULL, 0
};
extern s_hs_builtin_signature const g_hs_constant_false_alias_signature =
{
	_hs_type_boolean, 0, hs_return_constant_false, NULL, 0
};

long g_command_script_current_index;

#define k_script_crouch_speed_update_threshold 0.0001f

enum
{
	k_script_alertness_count = 5 // Zero releases the override. 1 through 4 give an alert level plus one.
};

/* Sets the current actor's order, destination point and speed or arrival radius.
   The helpers below write orders and persistent settings to the current command script.
   A move to a point with zero speed gives the same order as command_script_move_to_point.
   The high 16 bits of a point reference select the set and the low 16 select the point. */
inline void command_script_set_point(short type, long point_reference, real speed_or_radius)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = point_reference;
		script->primary_argument = speed_or_radius;
	}
}

inline void command_script_set_points(short type, long destination, long second_point, real speed_or_radius)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = destination;
		script->second_reference = second_point;
		script->primary_argument = speed_or_radius;
	}
}

inline void command_script_set_move_and_face(short type, long destination, long facing_point)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = destination;
		script->second_reference = facing_point;
	}
}

inline void command_script_set_reference(short type, long reference)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = reference;
	}
}

inline void command_script_set_look_target(short target_type, bool enable, long target_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->has_look_target = enable;
		if (enable)
		{
			script->look_target_type = target_type;
			script->look_target_index = target_index;
		}
	}
}

inline void command_script_set_speed_override(real speed)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		if (speed > 0.0f)
		{
			script->has_speed_override = true;
			script->speed_override = speed;
		}
		else
		{
			script->has_speed_override = false;
		}
	}
}

inline void command_script_set_grenade_target(short type, long point_reference, short selector)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = point_reference;
		script->selector = selector;
	}
}

inline void command_script_set_jump(short type, real angle_or_forward_speed, real speed_or_upward_speed)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->primary_argument = angle_or_forward_speed;
		script->secondary_argument = speed_or_upward_speed;
	}
}

inline void command_script_set_selector(short type, short selector)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->selector = selector;
	}
}

inline void command_script_set_crouch(bool enable, real duration)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->should_crouch = enable;
		if (duration > k_script_crouch_speed_update_threshold)
			script->crouch_speed = 1.0f / duration;
	}
}

inline void command_script_set_flight_turn(bool enable, real turn_scale)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->has_flight_turn_override = enable;
		if (enable)
			script->flight_turn_scale = turn_scale;
	}
}

inline void command_script_set_targeting_allowed(bool allow)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->allows_targeting = allow;
		if (allow)
			script->allows_looking = allow;
	}
}

inline void command_script_set_style(long style)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->style_tag_index = style;
		script->has_style_override = true;
	}
}

inline void command_script_set_alertness_override(short alert_level_plus_one)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && alert_level_plus_one >= 0 && alert_level_plus_one < k_script_alertness_count)
		command_script_get(script_index)->alertness_override = alert_level_plus_one;
}

inline long ai_index_get_starting_location_vehicle(long ai_index)
{
	long vehicle_index = NONE;
	if ((ai_index & k_ai_type_high_bits) == k_ai_type_high_bits)
	{
		vehicle_index = ai_find_starting_location_vehicle(ai_index);
	}
	return vehicle_index;
}

/* [339] Finds the parent vehicle of an actor's unit by actor or starting location.
   [340] Finds the first squad vehicle with the given starting location's name.
   Both return NONE if no vehicle matches. */
// @retail 0x2a5d70
void __stdcall hs_ai_actor_transport(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, ai_find_current_transport(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_ai_actor_transport_signature =
{
	_hs_type_vehicle, 0, hs_ai_actor_transport, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a5db0
void __stdcall hs_ai_starting_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, ai_index_get_starting_location_vehicle(arguments[0].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_ai_starting_vehicle_signature =
{
	_hs_type_vehicle, 0, hs_ai_starting_vehicle, NULL, 1,
	{ _hs_type_ai }
};

/* [341, 342] Block seats when true and reopen them when false, preserving temporary reservations.
   Search up to 64 seats including variant attachments.
   [341] Changes the first matching vehicle seat and returns true if found.
   [342] Changes all seats on each vehicle found and returns true for any vehicle index except NONE. */
// @retail 0x2a5e00
void __stdcall hs_ai_reserve_seat(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_set_seat_reserved(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reserve_seat_signature =
{
	_hs_type_boolean, 0, hs_ai_reserve_seat, NULL, 3,
	{ _hs_type_vehicle, _hs_type_string_id, _hs_type_boolean }
};

// @retail 0x2a5e60
void __stdcall hs_ai_reserve_all_seats(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_set_all_seats_reserved(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_reserve_all_seats_signature =
{
	_hs_type_boolean, 0, hs_ai_reserve_all_seats, NULL, 2,
	{ _hs_type_vehicle, _hs_type_boolean }
};

/* [343-346] Boarding sends actors to the vehicle. Loading requests immediate entry.
   Of the first 64 actors outside the outermost vehicle, those already boarding choose last.
   The nearest in each group chooses first. An optional seat mapping limits the choice. */
// @retail 0x2a5ec0
void __stdcall hs_ai_board_selected_seats(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0].long_integer, arguments[1].long_integer, arguments[2].long_integer, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_board_seats_signature =
{
	_hs_type_void, 0, hs_ai_board_selected_seats, NULL, 3,
	{ _hs_type_ai, _hs_type_unit, _hs_type_unit_seat_mapping }
};

// @retail 0x2a5f10
void __stdcall hs_ai_board_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0].long_integer, arguments[1].long_integer, NONE, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_board_vehicle_signature =
{
	_hs_type_void, 0, hs_ai_board_vehicle, NULL, 2,
	{ _hs_type_ai, _hs_type_unit }
};

// @retail 0x2a5f60
void __stdcall hs_ai_load_selected_seats(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0].long_integer, arguments[1].long_integer, arguments[2].long_integer, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_load_seats_signature =
{
	_hs_type_void, 0, hs_ai_load_selected_seats, NULL, 3,
	{ _hs_type_ai, _hs_type_unit, _hs_type_unit_seat_mapping }
};

// @retail 0x2a5fb0
void __stdcall hs_ai_load_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0].long_integer, arguments[1].long_integer, NONE, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_load_vehicle_signature =
{
	_hs_type_void, 0, hs_ai_load_vehicle, NULL, 2,
	{ _hs_type_ai, _hs_type_unit }
};

/* [347] Assigns seats in the selected squads' vehicles and tells the script how many boarding orders succeeded. */
// @retail 0x2a6000
void __stdcall hs_ai_board_squad_vehicles(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = ai_board_squad_vehicles(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_squad_boarding_signature =
{
	_hs_type_short_integer, 0, hs_ai_board_squad_vehicles, NULL, 1,
	{ _hs_type_ai }
};

/* [348, 349] Request vehicle exits for riders in mapped seats or all seats if no mapping is given. */
// @retail 0x2a6050
void __stdcall hs_ai_exit_selected_seats(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_exit_vehicles(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_exit_seats_signature =
{
	_hs_type_void, 0, hs_ai_exit_selected_seats, NULL, 2,
	{ _hs_type_ai, _hs_type_unit_seat_mapping }
};

// @retail 0x2a60a0
void __stdcall hs_ai_exit_vehicles(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_exit_vehicles(arguments[0].long_integer, NONE);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_exit_vehicles_signature =
{
	_hs_type_void, 0, hs_ai_exit_vehicles, NULL, 1,
	{ _hs_type_ai }
};

// [350, 351] Tests whether a vehicle is overturned or requests a flip to turn it upright.
// A missing vehicle fails the rollover test. A scripted flip has no flipper.
// @retail 0x2a60f0
void __stdcall hs_vehicle_is_overturned(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long vehicle_index = arguments[0].long_integer;
		bool overturned = false;

		if (vehicle_index != NONE)
			overturned = vehicle_is_overturned(vehicle_index);
		result.boolean = overturned;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_is_overturned_signature =
{
	_hs_type_boolean, 0, hs_vehicle_is_overturned, NULL, 1,
	{ _hs_type_vehicle }
};

// @retail 0x2a6150
void __stdcall hs_vehicle_request_flip(short function_index, long thread_index, bool initialize)
{
	s_unit_request request;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long vehicle_index = arguments[0].long_integer;

		request.type = _unit_request_vehicle_flip;
		request.vehicle_flip.flipper_index = NONE;
		unit_request_dispatch(vehicle_index, &request);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_request_flip_signature =
{
	_hs_type_void, 0, hs_vehicle_request_flip, NULL, 1,
	{ _hs_type_vehicle }
};

/* [352] Returns the highest alert level in the selection, or zero if there are no actors. */
// @retail 0x2a61b0
void __stdcall hs_ai_maximum_alertness(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = ai_get_maximum_alertness(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_maximum_alertness_signature =
{
	_hs_type_short_integer, 0, hs_ai_maximum_alertness, NULL, 1,
	{ _hs_type_ai }
};

// Sets whether a named flock can spawn. Returns true if AI is active and the flock exists.
// Existing members can still steer.
inline bool flock_set_spawning_named(long name, bool allow_spawning)
{
	bool result = false;
	long index = flock_find_by_name(name);
	if (index != NONE)
	{
		s_record_pool *flocks = g_ai_flock_pool;
		((s_flock *)flocks->data)[index & k_record_pool_index_mask].can_spawn = allow_spawning;
		result = true;
	}
	return result;
}

/* [353, 354] Enable or disable spawning in an existing flock and return true if the name is found. */
// @retail 0x2a6200
void __stdcall hs_flock_activate(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = flock_set_spawning_named(arguments[0].long_integer, true);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_flock_activate_signature =
{
	_hs_type_boolean, 0, hs_flock_activate, NULL, 1,
	{ _hs_type_string_id }
};

// @retail 0x2a6270
void __stdcall hs_flock_deactivate(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = flock_set_spawning_named(arguments[0].long_integer, false);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_flock_deactivate_signature =
{
	_hs_type_boolean, 0, hs_flock_deactivate, NULL, 1,
	{ _hs_type_string_id }
};

/* [355, 356] Return true on creation or deletion of a named scenario flock.
   Deletion detaches the members and marks them for deletion. */
// @retail 0x2a62e0
void __stdcall hs_flock_create(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = flock_create_by_name(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_flock_create_signature =
{
	_hs_type_boolean, 0, hs_flock_create, NULL, 1,
	{ _hs_type_string_id }
};

inline bool flock_delete_named(long name)
{
	bool result = false;
	long flock_index = flock_find_by_name(name);
	if (flock_index != NONE)
	{
		flock_destroy_with_members(flock_index);
		result = true;
	}
	return result;
}

// @retail 0x2a6330
void __stdcall hs_flock_delete(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = flock_delete_named(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_flock_delete_signature =
{
	_hs_type_boolean, 0, hs_flock_delete, NULL, 1,
	{ _hs_type_string_id }
};

/* [358] Asks a peeking unit to return to cover and returns true if it accepts.
   Supply an actor or a starting location, which selects the first matching squad member. */
// @retail 0x2a6390
void __stdcall hs_ai_request_cover(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_request_cover_pose(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_request_cover_signature =
{
	_hs_type_boolean, 0, hs_ai_request_cover, NULL, 1,
	{ _hs_type_ai }
};

/* [359, 360] The first selected actor speaks a line. [360] also asks it to look at a player.
   [361] Plays the line's first variant on an object.
   All return the duration as a real, rounded to signed 16-bit ticks at 30 per second. */
// @retail 0x2a63e0
void __stdcall hs_ai_speak(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real duration_ticks = (real)ai_play_vocalization(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, *(long *)&duration_ticks);
	}
}

extern s_hs_builtin_signature const g_hs_ai_speak_signature =
{
	_hs_type_real, 0, hs_ai_speak, NULL, 2,
	{ _hs_type_ai, _hs_type_string_id }
};

// @retail 0x2a6440
void __stdcall hs_ai_address_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real duration_ticks = (real)ai_speak_to_player(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, *(long *)&duration_ticks);
	}
}

extern s_hs_builtin_signature const g_hs_ai_address_player_signature =
{
	_hs_type_real, 0, hs_ai_address_player, NULL, 2,
	{ _hs_type_ai, _hs_type_string_id }
};

// @retail 0x2a64a0
void __stdcall hs_object_speak(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real duration = 0.0f;
		long name = arguments[1].long_integer;
		if (name != NONE)
			ai_dialogue_play_object_line(arguments[0].long_integer, name, &duration);
		duration *= k_script_ticks_per_second;
		long ticks = real_to_long(duration);
		duration = (real)(short)ticks;
		hs_thread_return_value(thread_index, *(long *)&duration);
	}
}

extern s_hs_builtin_signature const g_hs_object_speak_signature =
{
	_hs_type_real, 0, hs_object_speak, NULL, 2,
	{ _hs_type_object, _hs_type_string_id }
};

inline bool ai_scene_start(long name, long command_script_index,
	long first_ai_index, long second_ai_index, long third_ai_index)
{
	bool result = false;
	if (name != NONE)
		result = ai_scene_try_start(name, command_script_index, first_ai_index, second_ai_index, third_ai_index);
	return result;
}

/* [362-364] Report whether the named scene starts its joint command script
   with one, two or three AI selections. Dialogue changes can persist even if the script fails to start. */
// @retail 0x2a6530
void __stdcall hs_ai_start_solo_scene(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_scene_start(arguments[0].long_integer, arguments[1].short_integer,
			arguments[2].long_integer, NONE, NONE);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_solo_scene_signature =
{
	_hs_type_boolean, 0, hs_ai_start_solo_scene, NULL, 3,
	{ _hs_type_string_id, _hs_type_ai_command_script, _hs_type_ai }
};

// @retail 0x2a65a0
void __stdcall hs_ai_start_pair_scene(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_scene_start(arguments[0].long_integer, arguments[1].short_integer,
			arguments[2].long_integer, arguments[3].long_integer, NONE);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_pair_scene_signature =
{
	_hs_type_boolean, 0, hs_ai_start_pair_scene, NULL, 4,
	{ _hs_type_string_id, _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai }
};

// @retail 0x2a6610
void __stdcall hs_ai_start_trio_scene(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_scene_start(arguments[0].long_integer, arguments[1].short_integer,
			arguments[2].long_integer, arguments[3].long_integer, arguments[4].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_trio_scene_signature =
{
	_hs_type_boolean, 0, hs_ai_start_trio_scene, NULL, 5,
	{ _hs_type_string_id, _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai,
	  _hs_type_ai }
};

/* [365-367] Replace each actor's script queue, append a script or push one to the front.
   Replacement discards old scripts even on allocation failure. The caller's removal waits for the queue update.
   After a push, the actor tries to restart the interrupted order when it reaches the front. */
// @retail 0x2a6680
void __stdcall hs_ai_replace_scripts(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_replace_command_scripts(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_replace_scripts_signature =
{
	_hs_type_void, 0, hs_ai_replace_scripts, NULL, 2,
	{ _hs_type_ai, _hs_type_ai_command_script }
};

// @retail 0x2a66d0
void __stdcall hs_ai_enqueue_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_enqueue_command_script(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_enqueue_script_signature =
{
	_hs_type_void, 0, hs_ai_enqueue_script, NULL, 2,
	{ _hs_type_ai, _hs_type_ai_command_script }
};

// @retail 0x2a6720
void __stdcall hs_ai_push_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_push_command_script(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_push_script_signature =
{
	_hs_type_void, 0, hs_ai_push_script, NULL, 2,
	{ _hs_type_ai, _hs_type_ai_command_script }
};

/* [368, 369] Start a shared script thread for the first actor in each of two or three
   nonempty selections. The thread can start even if every queue insertion fails. */
// @retail 0x2a6770
void __stdcall hs_ai_run_pair_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		joint_command_script_start_pair(arguments[0].short_integer, arguments[1].long_integer,
			arguments[2].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_pair_script_signature =
{
	_hs_type_void, 0, hs_ai_run_pair_script, NULL, 3,
	{ _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai }
};

// @retail 0x2a67c0
void __stdcall hs_ai_run_trio_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		joint_command_script_start_trio(arguments[0].short_integer, arguments[1].long_integer,
			arguments[2].long_integer, arguments[3].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_trio_script_signature =
{
	_hs_type_void, 0, hs_ai_run_trio_script, NULL, 4,
	{ _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai, _hs_type_ai }
};

/* [370, 371] Test whether any selected actor has the specified script active or queued.
   The queue includes the active script even before its thread runs.
   [372] Counts one actor's queued scripts. An actor or starting location is required. */
// @retail 0x2a6810
void __stdcall hs_ai_is_script_running(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_is_command_script_running(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_script_running_signature =
{
	_hs_type_boolean, 0, hs_ai_is_script_running, NULL, 2,
	{ _hs_type_ai, _hs_type_ai_command_script }
};

// @retail 0x2a6870
void __stdcall hs_ai_has_queued_script(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = ai_has_command_script_queued(arguments[0].long_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_script_queued_signature =
{
	_hs_type_boolean, 0, hs_ai_has_queued_script, NULL, 2,
	{ _hs_type_ai, _hs_type_ai_command_script }
};

// @retail 0x2a68d0
void __stdcall hs_ai_script_count(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.short_integer = ai_command_script_count(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_ai_script_count_signature =
{
	_hs_type_short_integer, 0, hs_ai_script_count, NULL, 1,
	{ _hs_type_ai }
};

/* [373, 374] Hand the joint script's thread to a participant by scene role or nonnegative index.
   Unknown roles and excess indices leave the leader unchanged.
   A participant's script index of NONE ends the joint script. A failed push leaves zero,
   which passes the check. */
// @retail 0x2a6920
void __stdcall hs_command_select_role(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		joint_command_script_select_role(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_select_role_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_select_role, NULL, 1,
	{ _hs_type_string_id }
};

// @retail 0x2a6980
void __stdcall hs_command_select_participant(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short participant_index = arguments[0].short_integer;

		if (g_command_script_current_index != NONE)
		{
			s_command_script *script = command_script_get(g_command_script_current_index);

			script->type = _script_order_select_joint_role;
			if (script->joint_index != NONE)
				joint_command_script_set_leader(participant_index, script->joint_index);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_select_participant_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_select_participant, NULL, 1,
	{ _hs_type_short_integer }
};

/* [375-377] Transfer the thread to the first selected actor by replacing its queue
   or inserting the script at either end. A missing actor or the caller cannot receive it.
   The caller's script ends even on failure. */
// @retail 0x2a6a10
void __stdcall hs_command_transfer_replace(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_transfer_to_actor(arguments[0].long_integer, _script_transfer_overwrite);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_transfer_replace_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_transfer_replace, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a6a70
void __stdcall hs_command_transfer_push(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_transfer_to_actor(arguments[0].long_integer, _script_transfer_push);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_transfer_push_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_transfer_push, NULL, 1,
	{ _hs_type_ai }
};

// @retail 0x2a6ad0
void __stdcall hs_command_transfer_enqueue(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_transfer_to_actor(arguments[0].long_integer, _script_transfer_enqueue);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_transfer_enqueue_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_transfer_enqueue, NULL, 1,
	{ _hs_type_ai }
};

/* [378-383] Order the actor to fly to a point and stop, face a second point or fly through the destination.
   Each order accepts an optional arrival radius. A moving vehicle in forward flight
   handles a stop request by flying through its current position. */
// @retail 0x2a6b30
void __stdcall hs_command_approach_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(_script_order_fly_to_point, arguments[0].long_integer, k_default_arrival_radius);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_point_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_approach_point, NULL, 1,
	{ _hs_type_point_reference }
};

// @retail 0x2a6bc0
void __stdcall hs_command_approach_with_radius(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(_script_order_fly_to_point, arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_radius_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_approach_with_radius, NULL, 2,
	{ _hs_type_point_reference, _hs_type_real }
};

// @retail 0x2a6c50
void __stdcall hs_command_approach_and_turn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(_script_order_fly_to_point_and_face, arguments[0].long_integer,
			arguments[1].long_integer, k_default_arrival_radius);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_turn_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_approach_and_turn, NULL, 2,
	{ _hs_type_point_reference, _hs_type_point_reference }
};

// @retail 0x2a6ce0
void __stdcall hs_command_approach_turn_radius(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(_script_order_fly_to_point_and_face, arguments[0].long_integer,
			arguments[1].long_integer, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_approach_turn_radius_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_approach_turn_radius, NULL, 3,
	{ _hs_type_point_reference, _hs_type_point_reference, _hs_type_real }
};

// @retail 0x2a6d70
void __stdcall hs_command_fly_through(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(_script_order_fly_through, arguments[0].long_integer, k_default_arrival_radius);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_fly_through_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_fly_through, NULL, 1,
	{ _hs_type_point_reference }
};

// @retail 0x2a6e00
void __stdcall hs_command_fly_through_radius(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(_script_order_fly_through, arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_fly_through_radius_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_fly_through_radius, NULL, 2,
	{ _hs_type_point_reference, _hs_type_real }
};

/* [384-387] Order the actor to move to a point. A nonzero speed requests travel through it.
   With two points, the actor passes through the first toward the second.
   Goals within 0.1 units in the same sector can retain the previous pass-through setting.
   Swarms accept only one point and ignore speed. */
// @retail 0x2a6e90
void __stdcall hs_command_move_to_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(_script_order_move_to, arguments[0].long_integer, k_default_pass_through_speed);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_point_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_move_to_point, NULL, 1,
	{ _hs_type_point_reference }
};

// @retail 0x2a6f20
void __stdcall hs_command_move_with_pass_through_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(_script_order_move_to, arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_speed_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_move_with_pass_through_speed, NULL, 2,
	{ _hs_type_point_reference, _hs_type_real }
};

// @retail 0x2a6fb0
void __stdcall hs_command_move_to_and_pass(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(_script_order_move_to_and_pass, arguments[0].long_integer,
			arguments[1].long_integer, k_default_pass_through_speed);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_to_and_pass_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_move_to_and_pass, NULL, 2,
	{ _hs_type_point_reference, _hs_type_point_reference }
};

// @retail 0x2a7040
void __stdcall hs_command_move_to_and_pass_at_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(_script_order_move_to_and_pass, arguments[0].long_integer,
			arguments[1].long_integer, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_to_and_pass_at_speed_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_move_to_and_pass_at_speed, NULL, 3,
	{ _hs_type_point_reference, _hs_type_point_reference, _hs_type_real }
};

/* [388] Moves the actor to a point and sets its facing at the start of the move.
   The facing runs from the destination toward a second point. Coincident points set none.
   [389] Starts a move without waiting for arrival but can wait for a turn.
   Both reuse the previous order's first argument as speed, even a radius or wait time. */
// @retail 0x2a70d0
void __stdcall hs_command_move_and_face(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_move_and_face(_script_order_move_to_and_face, arguments[0].long_integer,
			arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_and_face_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_move_and_face, NULL, 2,
	{ _hs_type_point_reference, _hs_type_point_reference }
};

// @retail 0x2a7160
void __stdcall hs_command_start_move(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_reference(_script_order_start_move, arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_start_move_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_start_move, NULL, 1,
	{ _hs_type_point_reference }
};

/* [390] Orders the actor to move to the nearest point in the supplied set.
   Only the set matters. The command ignores the individual point in the reference. */
// @retail 0x2a71e0
void __stdcall hs_command_move_to_nearest(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_move_to_nearest(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_nearest_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_move_to_nearest, NULL, 1,
	{ _hs_type_point_reference }
};

/* [391] Returns true if the current actor is following a valid path. */
// @retail 0x2a7240
void __stdcall hs_command_is_following_path(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	long actor_index = g_command_script_current_actor_index;
	bool is_following = false;
	if (actor_index != NONE)
	{
		s_actor_moving *actor = actor_moving_get(actor_index);
		if (actor->has_valid_path && actor->route_status == k_route_following)
			is_following = true;
	}
	result.boolean = is_following;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_command_is_following_path_signature =
{
	_hs_type_boolean, 0, hs_command_is_following_path, NULL, 0
};

/* [392-394] Set or clear only the look target. Prefer the nearest player the actor
   notices or remembers, then the nearest by head position. No player clears the target. */
// @retail 0x2a72a0
void __stdcall hs_command_look_at_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_look_target(_script_target_point, arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_look_point_signature =
{
	_hs_type_void, 0, hs_command_look_at_point, NULL, 2,
	{ _hs_type_boolean, _hs_type_point_reference }
};

// @retail 0x2a7310
void __stdcall hs_command_look_at_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_look_at_player(arguments[0].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_look_player_signature =
{
	_hs_type_void, 0, hs_command_look_at_player, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a7350
void __stdcall hs_command_look_at_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_look_target(_script_target_object, arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_look_object_signature =
{
	_hs_type_void, 0, hs_command_look_at_object, NULL, 2,
	{ _hs_type_boolean, _hs_type_object }
};

inline void command_script_face_point(bool enable, long point_reference)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		command_script_target_point(enable, point_reference);
		if (enable)
		{
			script->should_face_target = true;
			script->lowers_weapon = true;
		}
	}
}

inline void command_script_face_object(bool enable, long object_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		command_script_target_object(enable, object_index);
		if (enable)
		{
			script->should_face_target = true;
			script->lowers_weapon = true;
		}
	}
}

/* [395-397] Set or clear both look and aim targets. Setting a target cancels
   the request to lower the weapon. Finding no player clears both targets. */
// @retail 0x2a73c0
void __stdcall hs_command_aim_at_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_target_point(arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_aim_point_signature =
{
	_hs_type_void, 0, hs_command_aim_at_point, NULL, 2,
	{ _hs_type_boolean, _hs_type_point_reference }
};

// @retail 0x2a7410
void __stdcall hs_command_aim_at_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_target_player(arguments[0].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_aim_player_signature =
{
	_hs_type_void, 0, hs_command_aim_at_player, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a7450
void __stdcall hs_command_aim_at_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_target_object(arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_aim_object_signature =
{
	_hs_type_void, 0, hs_command_aim_at_object, NULL, 2,
	{ _hs_type_boolean, _hs_type_object }
};

/* [398-400] Set a point, player or object as the actor's facing, look and aim target.
   The actor lowers its weapon unless firing. Disabling clears only the look and aim targets.
   Finding no player also clears both targets. */
// @retail 0x2a74a0
void __stdcall hs_command_face_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_face_point(arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_face_point_signature =
{
	_hs_type_void, 0, hs_command_face_point, NULL, 2,
	{ _hs_type_boolean, _hs_type_point_reference }
};

// @retail 0x2a7520
void __stdcall hs_command_face_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool enable = arguments[0].boolean;
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			s_command_script *script = command_script_get(script_index);
			command_script_target_player(enable);
			if (enable)
			{
				script->should_face_target = true;
				script->lowers_weapon = true;
			}
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_face_player_signature =
{
	_hs_type_void, 0, hs_command_face_player, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a75a0
void __stdcall hs_command_face_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_face_object(arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_face_object_signature =
{
	_hs_type_void, 0, hs_command_face_object, NULL, 2,
	{ _hs_type_boolean, _hs_type_object }
};

/* [401] Orders the actor to travel a given distance along a heading and face a direction
   relative to the move. Both angles use degrees. The facing angle selects one of four directions. */
// @retail 0x2a7620
void __stdcall hs_command_move_by_heading(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_move_by_heading(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_heading_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_move_by_heading, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

/* [402] Requests a script wait in seconds, rounded to game ticks.
   A negative value in the signed 16-bit timer never expires. */
// @retail 0x2a7690
void __stdcall hs_command_wait(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_wait_seconds(arguments[0].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_wait_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_wait, NULL, 1,
	{ _hs_type_real }
};

/* [403-405] Sets or clears the actor's request to fire with or without a target. Requesting fire at an object
   or point other than NONE sets the aim target and clears the separate look target. */
// @retail 0x2a76f0
void __stdcall hs_command_set_firing(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->is_firing = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_firing_signature =
{
	_hs_type_void, 0, hs_command_set_firing, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a7750
void __stdcall hs_command_fire_at_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_fire_at_object(arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_object_fire_signature =
{
	_hs_type_void, 0, hs_command_fire_at_object, NULL, 2,
	{ _hs_type_boolean, _hs_type_object }
};

// @retail 0x2a7790
void __stdcall hs_command_fire_at_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_fire_at_point(arguments[0].boolean, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_point_fire_signature =
{
	_hs_type_void, 0, hs_command_fire_at_point, NULL, 2,
	{ _hs_type_boolean, _hs_type_point_reference }
};

/* [406] Sets or releases the actor's speed override.
   A positive value sets the speed scale. Zero or a negative value releases the override. */
// @retail 0x2a77d0
void __stdcall hs_command_set_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_speed_override(arguments[0].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_speed_signature =
{
	_hs_type_void, 0, hs_command_set_speed, NULL, 1,
	{ _hs_type_real }
};

/* [407] Orders the actor to throw a grenade toward a script point.
   It needs a valid point and a character with grenade settings.
   The actor gets a grenade before the attempt. The order stores the second
   argument (0 through 2, otherwise 0) but ignores it when preparing the throw. */
// @retail 0x2a7850
void __stdcall hs_command_throw_grenade(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_grenade_target(_script_order_throw_grenade, arguments[0].long_integer,
			arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_throw_grenade_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_throw_grenade, NULL, 2,
	{ _hs_type_point_reference, _hs_type_short_integer }
};

/* [408, 409] Order the current actor to jump.
   The first command takes an angle in degrees and a speed.
   The second takes separate forward and upward speeds. */
// @retail 0x2a78e0
void __stdcall hs_command_jump_by_angle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_jump(_script_order_jump_by_angle, arguments[0].real_value, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_jump_angle_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_jump_by_angle, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

// @retail 0x2a7970
void __stdcall hs_command_jump_velocity(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_jump(_script_order_jump_by_velocity, arguments[0].real_value, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_jump_velocity_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_jump_velocity, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

/* [410] Requests a dialogue wait and yields, but the script rejects the order.
   The unused update waits while the unit's dialogue request has priority 14
   (k_dialogue_adopted_priority in command_scripts.cpp) and ignores the argument. */
// @retail 0x2a7a00
void __stdcall hs_command_wait_for_dialogue(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_selector(_script_order_wait_for_dialogue, arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_dialogue_wait_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_wait_for_dialogue, NULL, 1,
	{ _hs_type_short_integer }
};

/* [411-413] Request a sound on the actor's unit and wait for its duration, zero on failure.
   Optional factors scale the wait and playback (0 through 1), respectively. Both default to 1.
   The wait rounds to ticks. A negative signed 16-bit timer never expires. */
// @retail 0x2a7a80
void __stdcall hs_command_play_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			ai_play_sound_and_wait(g_command_script_current_actor_index, script_index, k_script_sound_default_label,
				arguments[0].long_integer, k_default_command_wait_scale, k_default_command_sound_scale);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_play_sound_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_play_sound, NULL, 1,
	{ _hs_type_sound }
};

// @retail 0x2a7b00
void __stdcall hs_command_play_timed_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			ai_play_sound_and_wait(g_command_script_current_actor_index, script_index, k_script_sound_default_label,
				arguments[0].long_integer, arguments[1].real_value, k_default_command_sound_scale);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_timed_sound_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_play_timed_sound, NULL, 2,
	{ _hs_type_sound, _hs_type_real }
};

// @retail 0x2a7b80
void __stdcall hs_command_play_scaled_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			ai_play_sound_and_wait(g_command_script_current_actor_index, script_index, k_script_sound_default_label,
				arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_scaled_sound_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_play_scaled_sound, NULL, 3,
	{ _hs_type_sound, _hs_type_real, _hs_type_real }
};

/* [414] Requests a fade and frees the sound's slot if the sound has one.
   The slot is freed even if the source cannot fade. The thread yields either way. */
// @retail 0x2a7c00
void __stdcall hs_command_stop_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_fade_and_release(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_stop_sound_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_stop_sound, NULL, 1,
	{ _hs_type_sound }
};

/* [415] Starts a scripted animation on the actor's unit. The third argument scales the wait
   for the remaining base animation, rounded to ticks. Failure or an overlay alone gives zero ticks.
   A negative signed 16-bit timer never expires. [416] Stops a scripted base animation without waiting. */
// @retail 0x2a7c60
void __stdcall hs_command_play_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_play_animation(arguments[0].long_integer, arguments[1].long_integer, arguments[2].real_value,
			arguments[3].boolean);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_play_animation_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_play_animation, NULL, 4,
	{ _hs_type_animation_graph, _hs_type_string_id, _hs_type_real, _hs_type_boolean }
};

// @retail 0x2a7cd0
void __stdcall hs_command_stop_animation(short function_index, long thread_index, bool initialize)
{
	command_script_stop_animation();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_command_stop_animation_signature =
{
	_hs_type_void, 0, hs_command_stop_animation, NULL, 0
};

/* [417] Requests the named line in the actor's voice and waits for the sound's duration.
   The thread yields even without an actor or a sound. */
// @retail 0x2a7cf0
void __stdcall hs_command_speak(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		if (g_command_script_current_index != NONE && g_command_script_current_actor_index != NONE)
		{
			ai_dialogue_play_actor_line(arguments[0].long_integer, g_command_script_current_actor_index,
				g_command_script_current_index, NULL);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_speak_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_speak, NULL, 1,
	{ _hs_type_string_id }
};

/* [418] Requests the current actor's death. A selector of 1 requests a silent kill. */
// @retail 0x2a7d70
void __stdcall hs_command_kill_actor(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_selector(_script_order_kill, arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_kill_actor_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_kill_actor, NULL, 1,
	{ _hs_type_short_integer }
};

/* [419] Moves the actor's outermost parent or its own unit to the first point
   and turns it toward the second. Both points must be valid.
   Only flying actors can tilt up or down. An unusable direction falls back to the unit's facing. */
// @retail 0x2a7df0
void __stdcall hs_command_teleport_actor(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_teleport_actor(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_teleport_actor_signature =
{
	_hs_type_void, 0, hs_command_teleport_actor, NULL, 2,
	{ _hs_type_point_reference, _hs_type_point_reference }
};

/* [421] Overrides the actor's animation mode.
   Indices 0 through 6 select a mode from g_command_script_animation_mode_table
   in command_script_targeting.cpp. Other values clear the override. */
// @retail 0x2a7e40
void __stdcall hs_command_set_animation_mode(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_animation_mode(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_animation_mode_signature =
{
	_hs_type_void, 0, hs_command_set_animation_mode, NULL, 1,
	{ _hs_type_short_integer }
};

/* [422, 423] Set whether the actor crouches, with an optional transition time.
   The timed crouch uses the reciprocal of the duration as its speed.
   Durations at or below 0.0001 leave the speed unchanged. */
// @retail 0x2a7e80
void __stdcall hs_command_crouch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->should_crouch = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_crouch_signature =
{
	_hs_type_void, 0, hs_command_crouch, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a7ee0
void __stdcall hs_command_timed_crouch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_crouch(arguments[0].boolean, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_timed_crouch_signature =
{
	_hs_type_void, 0, hs_command_timed_crouch, NULL, 2,
	{ _hs_type_boolean, _hs_type_real }
};

/* [420, 424] Both calls evaluate their arguments and yield without issuing an order.
   One takes two integers and the other takes a real. */
// @retail 0x2a7f60
void __stdcall hs_command_yield(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_yield_integers_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_yield, NULL, 2,
	{ _hs_type_long_integer, _hs_type_short_integer }
};
extern s_hs_builtin_signature const g_hs_command_yield_real_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_yield, NULL, 1,
	{ _hs_type_real }
};

/* [425, 426] Request vehicle entry or the selected behavior and wait for control to return.
   Entry can fail. A previous weapon deployment can cause either behavior to be skipped. */
// @retail 0x2a7fc0
void __stdcall hs_command_enter_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_reference(_script_order_enter_vehicle, arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_enter_vehicle_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_enter_vehicle, NULL, 1,
	{ _hs_type_vehicle }
};

// @retail 0x2a8040
void __stdcall hs_command_run_behavior(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_selector(_script_order_run_behavior, arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_run_behavior_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_run_behavior, NULL, 1,
	{ _hs_type_ai_behavior }
};

/* [427] Asks the actor to lead a formation toward the second point and crouch even if formation fails.
   The modes run from 0 (a line) through 5 (a wedge). command_script_targeting.h describes them.
   Other modes give no order. Invitations need at least two other actors
   of the same behavior class in the given AI group or, for NONE, the leader's squad. */
// @retail 0x2a80c0
void __stdcall hs_command_set_formation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_formation(arguments[0].short_integer, arguments[1].long_integer, arguments[2].long_integer,
			arguments[3].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_formation_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_set_formation, NULL, 4,
	{ _hs_type_short_integer, _hs_type_ai, _hs_type_point_reference, _hs_type_point_reference }
};

/* [428] Requests weapon deployment at a script point. Deployment leaves the started
   flag set, so the next order that checks it can skip its behavior. */
// @retail 0x2a8130
void __stdcall hs_command_deploy(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_reference(_script_order_deploy_weapon, arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_deploy_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_deploy, NULL, 1,
	{ _hs_type_point_reference }
};

/* [429-432] Have the actor approach or follow an object or, for NONE, the nearest player in range.
   Approach waits for arrival or target loss. Follow resumes the script on finding a target.
   The distances set the stopping range, search radius from the actor and follow radius from first arrival. */
// @retail 0x2a81b0
void __stdcall hs_command_approach_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_approach_object(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value,
			arguments[3].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_object_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_approach_object, NULL, 4,
	{ _hs_type_object, _hs_type_real, _hs_type_real, _hs_type_real }
};

// @retail 0x2a8220
void __stdcall hs_command_follow_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_start_object_follow(arguments[0].long_integer, arguments[1].real_value,
			arguments[2].real_value, arguments[3].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_follow_object_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_follow_object, NULL, 4,
	{ _hs_type_object, _hs_type_real, _hs_type_real, _hs_type_real }
};

// @retail 0x2a8290
void __stdcall hs_command_approach_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_approach_nearest_player(arguments[0].real_value, arguments[1].real_value,
			arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_player_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_approach_player, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

// @retail 0x2a8300
void __stdcall hs_command_follow_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_start_player_follow(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_follow_player_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_follow_player, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

/* [433] Cancels a pending or active follow order and yields.
   Canceling also disables look and aim targets, even unrelated ones. */
// @retail 0x2a8370
void __stdcall hs_command_stop_following(short function_index, long thread_index, bool initialize)
{
	if (g_command_script_current_index != NONE)
		command_script_clear_follow_target(g_command_script_current_index);
	hs_thread_return_value(thread_index, 0);
	hs_thread_set_sleep(thread_index, k_hs_thread_sleep_command_script);
}

extern s_hs_builtin_signature const g_hs_command_stop_following_signature =
{
	_hs_type_void, k_hs_yields_to_command_script_flag, hs_command_stop_following, NULL, 0
};

/* [434, 435] Set whether the actor ignores obstacles or overrides its flight turn scale.
   In forward flight, zero lets the actor choose. Urgent turns can raise the scale. */
// @retail 0x2a83b0
void __stdcall hs_command_ignore_obstacles(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->ignores_obstacles = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_ignore_obstacles_signature =
{
	_hs_type_void, 0, hs_command_ignore_obstacles, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a8410
void __stdcall hs_command_override_flight_turn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_flight_turn(arguments[0].boolean, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_flight_turn_signature =
{
	_hs_type_void, 0, hs_command_override_flight_turn, NULL, 2,
	{ _hs_type_boolean, _hs_type_real }
};

/* [436] Sets the forward speed of the vehicle the actor is driving.
   The change is immediate and clears speed along the vehicle's own left and up axes.
   The script keeps the forward speed as its override. The command does nothing for a passenger. */
// @retail 0x2a8480
void __stdcall hs_command_set_vehicle_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_vehicle_speed(arguments[0].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_vehicle_speed_signature =
{
	_hs_type_void, 0, hs_command_set_vehicle_speed, NULL, 1,
	{ _hs_type_real }
};

/* [437] Sets whether the script requests boost when applying controls.
   A nonflying actor in an airborne vehicle keeps its previous boost request. */
// @retail 0x2a84c0
void __stdcall hs_command_boost(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->should_boost = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_boost_signature =
{
	_hs_type_void, 0, hs_command_boost, NULL, 1,
	{ _hs_type_boolean }
};

/* [438-440] Set independent conditions for ending the script: hazard alert or higher,
   recent body or shield damage, or reaching an alert limit. A limit of 10 or more
   disables only the numeric test. */
// @retail 0x2a8520
void __stdcall hs_command_end_on_alert(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->ends_on_alert = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_alert_exit_signature =
{
	_hs_type_void, 0, hs_command_end_on_alert, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a8580
void __stdcall hs_command_end_on_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->ends_on_damage = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_damage_exit_signature =
{
	_hs_type_void, 0, hs_command_end_on_damage, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a85e0
void __stdcall hs_command_set_alert_limit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->alert_limit = arguments[0].short_integer;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_alert_limit_signature =
{
	_hs_type_void, 0, hs_command_set_alert_limit, NULL, 1,
	{ _hs_type_short_integer }
};

/* [441-443] Control whether the actor may target, look or move.
   Allowing targeting also allows looking.
   Disabling targeting leaves looking unchanged. Movement has its own permission. */
// @retail 0x2a8640
void __stdcall hs_command_allow_targeting(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_targeting_allowed(arguments[0].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_targeting_signature =
{
	_hs_type_void, 0, hs_command_allow_targeting, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a86b0
void __stdcall hs_command_allow_looking(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->allows_looking = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_looking_signature =
{
	_hs_type_void, 0, hs_command_allow_looking, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a8710
void __stdcall hs_command_allow_movement(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->allows_movement = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_movement_signature =
{
	_hs_type_void, 0, hs_command_allow_movement, NULL, 1,
	{ _hs_type_boolean }
};

/* [444, 445] Set whether the current script allows speech or suppresses vocalizations.
   The script stores the two settings in separate flags. */
// @retail 0x2a8770
void __stdcall hs_command_allow_vocalizations(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->allows_vocalizations = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_vocalizations_signature =
{
	_hs_type_void, 0, hs_command_allow_vocalizations, NULL, 1,
	{ _hs_type_boolean }
};

// Sets whether the running command script suppresses AI speech.
// While suppression is on, the script keeps at least two seconds on the shared silence timer.
// @retail 0x2a87d0
void __stdcall hs_command_suppress_vocalizations(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->suppresses_vocalizations = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_suppress_vocalizations_signature =
{
	_hs_type_void, 0, hs_command_suppress_vocalizations, NULL, 1,
	{ _hs_type_boolean }
};

/* [446, 447] Override the actor's style or alertness.
   Alertness 0 releases the override. Values 1 through 4 select inactive, baseline,
   hazard and fast notice, in that order. Other values leave the override unchanged. */
// @retail 0x2a8830
void __stdcall hs_command_set_style(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_style(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_style_signature =
{
	_hs_type_void, 0, hs_command_set_style, NULL, 1,
	{ _hs_type_style }
};

// @retail 0x2a88a0
void __stdcall hs_command_override_alertness(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_alertness_override(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_override_alertness_signature =
{
	_hs_type_void, 0, hs_command_override_alertness, NULL, 1,
	{ _hs_type_short_integer }
};

/* [448] Controls whether the actor retries its path during the current command script. */
// @retail 0x2a8910
void __stdcall hs_command_retry_path(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
			command_script_get(script_index)->retries_failed_paths = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_retry_path_signature =
{
	_hs_type_void, 0, hs_command_retry_path, NULL, 1,
	{ _hs_type_boolean }
};

/* [449] Gives camera control to the script or releases it. */
// @retail 0x2a8970
void __stdcall hs_camera_set_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_enabled(arguments[0].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_set_control_signature =
{
	_hs_type_void, 0, hs_camera_set_control, NULL, 1,
	{ _hs_type_boolean }
};

/* [450, 451] Move the camera to a point that can be relative to an object.
   The duration uses ticks at 30 per second. */
// @retail 0x2a89b0
void __stdcall hs_camera_set_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_point(arguments[0].short_integer, arguments[1].short_integer, NONE);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_set_point_signature =
{
	_hs_type_void, 0, hs_camera_set_point, NULL, 2,
	{ _hs_type_cutscene_camera_point, _hs_type_short_integer }
};

// @retail 0x2a8a00
void __stdcall hs_camera_set_relative_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_point(arguments[0].short_integer, arguments[1].short_integer, arguments[2].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_relative_point_signature =
{
	_hs_type_void, 0, hs_camera_set_relative_point, NULL, 3,
	{ _hs_type_cutscene_camera_point, _hs_type_short_integer, _hs_type_object }
};

/* [452, 453] Play a camera animation.
   A unit can synchronize the camera to its scripted animation.
   A cutscene flag places the camera animation in the scene. */
// @retail 0x2a8a50
void __stdcall hs_camera_play_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_start_animation(arguments[0].long_integer, arguments[1].long_integer, NONE, NONE);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_animation_signature =
{
	_hs_type_void, 0, hs_camera_play_animation, NULL, 2,
	{ _hs_type_animation_graph, _hs_type_string_id }
};

// @retail 0x2a8aa0
void __stdcall hs_camera_play_relative_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_start_animation(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].long_integer, arguments[3].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_relative_animation_signature =
{
	_hs_type_void, 0, hs_camera_play_relative_animation, NULL, 4,
	{ _hs_type_animation_graph, _hs_type_string_id, _hs_type_unit, _hs_type_cutscene_flag }
};

/* [454, 455] Request resources visible from a given animation frame or fixed camera point.
   The request starts at once, wherever the camera is now, so a script can prepare a later view.
   Frames count from the start at 30 per second. */
// @retail 0x2a8af0
void __stdcall hs_camera_predict_frame(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_frame_request_resources(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].long_integer, arguments[3].short_integer, arguments[4].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_predict_frame_signature =
{
	_hs_type_void, 0, hs_camera_predict_frame, NULL, 5,
	{ _hs_type_animation_graph, _hs_type_string_id, _hs_type_unit, _hs_type_cutscene_flag,
	  _hs_type_long_integer }
};

// @retail 0x2a8b40
void __stdcall hs_camera_predict_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_point_request_resources(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_predict_point_signature =
{
	_hs_type_void, 0, hs_camera_predict_point, NULL, 1,
	{ _hs_type_cutscene_camera_point }
};

// [456] Requests the unit's first-person view. NONE leaves the camera unchanged.
// The camera checks that the unit still exists when it builds the view. A depleted body can change
// the eye position but does not prevent the view.
// @retail 0x2a8b80
void __stdcall hs_camera_use_first_person(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE)
		{
			g_camera_scripting_globals->mode = _camera_scripting_mode_first_person;
			g_camera_scripting_globals->has_new_command = true;
			g_camera_scripting_globals->object_index = unit_index;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_first_person_signature =
{
	_hs_type_void, 0, hs_camera_use_first_person, NULL, 1,
	{ _hs_type_unit }
};

/* [459] Returns the remaining point transition or animation time in ticks at 30 per second.
   Pans use a separate timer. */
// @retail 0x2a8bd0
void __stdcall hs_evaluate_camera_duration(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	long ticks = real_to_long((real)g_camera_scripting_globals->ticks *
		g_game_time_globals->seconds_per_tick * k_script_ticks_per_second);
	result.short_integer = (short)ticks;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_camera_duration_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_camera_duration, NULL, 0
};

/* [460] Changes the cutscene field of view in degrees over a duration in ticks at 30 per second.
   An invalid angle restores the default view. */
// @retail 0x2a8c20
void __stdcall hs_camera_set_view_angle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_field_of_view(arguments[0].real_value, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_view_angle_signature =
{
	_hs_type_void, 0, hs_camera_set_view_angle, NULL, 2,
	{ _hs_type_real, _hs_type_short_integer }
};

/* [461] Pans at constant speed from the last camera point.
   Zero cuts straight to the new point. A negative duration passes through to point mode. */
// @retail 0x2a8c70
void __stdcall hs_camera_pan_to_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_pan_to_point(arguments[0].short_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_constant_pan_signature =
{
	_hs_type_void, 0, hs_camera_pan_to_point, NULL, 2,
	{ _hs_type_cutscene_camera_point, _hs_type_short_integer }
};

/* [462] Cuts to the first point and pans to the second. An invalid start keeps the stored pose.
   Total, acceleration and deceleration times use ticks at 30 per second.
   Starting and ending speeds are fractions of peak speed. A failed speed profile
   gives a constant-speed pan for positive durations or point mode otherwise. */
// @retail 0x2a8cc0
void __stdcall hs_camera_pan_between_points(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_pan_between_points(arguments[0].short_integer, arguments[1].short_integer,
			arguments[2].short_integer,
			arguments[3].short_integer, arguments[4].real_value, arguments[5].short_integer, arguments[6].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_profiled_pan_signature =
{
	_hs_type_void, 0, hs_camera_pan_between_points, NULL, 7,
	{ _hs_type_cutscene_camera_point, _hs_type_cutscene_camera_point, _hs_type_short_integer, _hs_type_short_integer,
	  _hs_type_real, _hs_type_short_integer, _hs_type_real }
};

/* [468, 469] Returns the campaign difficulty. The first query treats Easy as Normal and the second
   returns the selected difficulty. Outside the campaign both return Normal. */
// @retail 0x2a8d30
void __stdcall hs_game_difficulty_clamped(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_current_game *game = g_current_game;
	if (game->game_mode == _game_mode_campaign_level)
	{
		long difficulty = game->difficulty;
		result.short_integer = (short)difficulty;
		if ((short)difficulty > _game_difficulty_normal)
			goto done;
	}
	result.short_integer = _game_difficulty_normal;
done:
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_game_clamped_difficulty_signature =
{
	_hs_type_game_difficulty, 0, hs_game_difficulty_clamped, NULL, 0
};

// @retail 0x2a8d70
void __stdcall hs_evaluate_game_difficulty(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_current_game *game = g_current_game;
	if (game->game_mode == _game_mode_campaign_level)
		result.short_integer = game->difficulty;
	else
		result.short_integer = _game_difficulty_normal;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_game_difficulty_signature =
{
	_hs_type_game_difficulty, 0, hs_evaluate_game_difficulty, NULL, 0
};

/* [470-472] Keep areas visible from an object's outermost parent or a camera point active.
   NONE, a lost object or a point outside all map regions clears the focus. */
// @retail 0x2a8dc0
void __stdcall hs_game_focus_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0].long_integer;
		s_current_game *game = g_current_game;
		if (object_index == NONE)
		{
			game->focus_type = _game_focus_none;
		}
		else
		{
			game->focus_object_index = object_index;
			game->focus_type = _game_focus_object;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_focus_object_signature =
{
	_hs_type_void, 0, hs_game_focus_object, NULL, 1,
	{ _hs_type_object }
};

// @retail 0x2a8e30
void __stdcall hs_game_focus_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		game_focus_point_set(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_focus_point_signature =
{
	_hs_type_void, 0, hs_game_focus_point, NULL, 1,
	{ _hs_type_cutscene_camera_point }
};

// @retail 0x2a8e70
void __stdcall hs_game_clear_focus(short function_index, long thread_index, bool initialize)
{
	g_current_game->focus_type = _game_focus_none;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_game_clear_focus_signature =
{
	_hs_type_void, 0, hs_game_clear_focus, NULL, 0
};

/* [473] Resets zoom for all four local player slots. */
// @retail 0x2a8e90
void __stdcall hs_players_reset_zoom(short function_index, long thread_index, bool initialize)
{
	for (long i = 0; i < (long)NUMBEROF(g_player_control_globals->entries); i++)
	{
		s_player_control_view *entry = &g_player_control_globals->entries[i];
		entry->desired_zoom_level = NONE;
		entry->is_zoom_held = false;
	}
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_players_reset_zoom_signature =
{
	_hs_type_void, 0, hs_players_reset_zoom, NULL, 0
};

/* [474, 475] A script can switch control on or off for all players at once.
   With control enabled, a separate flag limits local players to looking. */
// @retail 0x2a8ee0
void __stdcall hs_players_enable_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		// A bool store loads the assignments pointer before the inversion.
		*(bool *)&g_local_player_assignments->control_disabled = !arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_players_enable_control_signature =
{
	_hs_type_void, 0, hs_players_enable_control, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a8f30
void __stdcall hs_players_allow_look_only(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_local_player_assignments->allows_look_only = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_look_only_signature =
{
	_hs_type_void, 0, hs_players_allow_look_only, NULL, 1,
	{ _hs_type_boolean }
};

/* [476, 477] Report true if any player's flashlight reaches full brightness
   or any player's camouflage reaches full strength, respectively. */
// @retail 0x2a8f80
void __stdcall hs_player_flashlight_is_at_full_brightness(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = players_any_flashlight_is_at_full_brightness();
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_flashlight_query_signature =
{
	_hs_type_boolean, 0, hs_player_flashlight_is_at_full_brightness, NULL, 0
};

// @retail 0x2a8fa0
void __stdcall hs_player_is_fully_camouflaged(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = players_any_is_fully_camouflaged();
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_camouflage_query_signature =
{
	_hs_type_boolean, 0, hs_player_is_fully_camouflaged, NULL, 0
};

/* [478] Sets whether players can look and returns the requested setting.
   Disabling look resets zoom each update for local players with units. */
// @retail 0x2a8fc0
void __stdcall hs_player_enable_look(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool enabled = arguments[0].boolean;
		dword *flags = &g_player_control_globals->look_restrictions;
		SET_FLAG(*flags, (long)_player_look_disabled_bit, !enabled);
		result.boolean = enabled;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_player_enable_look_signature =
{
	_hs_type_boolean, 0, hs_player_enable_look, NULL, 1,
	{ _hs_type_boolean }
};

/* [479] Clears action history, forced pitch and suppression flags. All input locks survive. */
// @retail 0x2a9020
void __stdcall hs_player_reset_actions(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->action_mask = 0;
	globals->suppression_mask = 0;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_reset_actions_signature =
{
	_hs_type_void, 0, hs_player_reset_actions, NULL, 0
};

/* [480-487] Return true if any local player has recorded the action since the last reset.
   Tests leave the bits set. Any positive pressure on the main trigger counts. */
// @retail 0x2a9040
void __stdcall hs_player_has_requested_jump(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_jump);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_jump_query_signature =
{
	_hs_type_boolean, 0, hs_player_has_requested_jump, NULL, 0
};

// @retail 0x2a9070
void __stdcall hs_player_has_main_trigger_input(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_trigger_input);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_trigger_query_signature =
{
	_hs_type_boolean, 0, hs_player_has_main_trigger_input, NULL, 0
};

// @retail 0x2a90a0
void __stdcall hs_player_has_requested_grenade(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_grenade);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_grenade_throw_signature =
{
	_hs_type_boolean, 0, hs_player_has_requested_grenade, NULL, 0
};

// @retail 0x2a90d0
void __stdcall hs_player_has_requested_light(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_flashlight);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_light_toggle_signature =
{
	_hs_type_boolean, 0, hs_player_has_requested_light, NULL, 0
};

// @retail 0x2a9100
void __stdcall hs_player_has_requested_zoom(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_zoom);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_zoom_request_signature =
{
	_hs_type_boolean, 0, hs_player_has_requested_zoom, NULL, 0
};

// @retail 0x2a9130
void __stdcall hs_player_has_requested_weapon_switch(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_weapon_switch);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_weapon_switch_signature =
{
	_hs_type_boolean, 0, hs_player_has_requested_weapon_switch, NULL, 0
};

// @retail 0x2a9160
void __stdcall hs_player_has_requested_grenade_switch(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_grenade_switch);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_grenade_switch_signature =
{
	_hs_type_boolean, 0, hs_player_has_requested_grenade_switch, NULL, 0
};

// @retail 0x2a9190
void __stdcall hs_player_has_requested_melee(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_melee);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_melee_query_signature =
{
	_hs_type_boolean, 0, hs_player_has_requested_melee, NULL, 0
};

/* [488-490] Report recorded Use, Confirm or Cancel requests and suppress and lock the tested action.
   Suppression leaves the Use button's down bit intact. Scripts miss gamepad Use presses because
   the simulation detects them from that bit after the input filter records requests.
   Confirm can still request a revert.
   After reset, a release clears Confirm or Cancel. The first gamepad sample unlocks Use even if held. */
// @retail 0x2a91c0
void __stdcall hs_player_has_primary_interaction(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->suppression_flags.has_requested_interaction = true;
	globals->input_lock_flags.has_requested_interaction = true;
	result.boolean = TEST_FIELD_BIT(globals->action_flags.has_requested_interaction);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_primary_interaction_signature =
{
	_hs_type_boolean, 0, hs_player_has_primary_interaction, NULL, 0
};

// @retail 0x2a9200
void __stdcall hs_player_has_confirm_input(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->suppression_flags.has_confirmed = true;
	globals->input_lock_flags.has_confirmed = true;
	result.boolean = TEST_FIELD_BIT(globals->action_flags.has_confirmed);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_confirm_query_signature =
{
	_hs_type_boolean, 0, hs_player_has_confirm_input, NULL, 0
};

// @retail 0x2a9240
void __stdcall hs_player_has_cancel_input(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->suppression_flags.has_cancelled = true;
	globals->input_lock_flags.has_cancelled = true;
	result.boolean = TEST_FIELD_BIT(globals->action_flags.has_cancelled);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_cancel_query_signature =
{
	_hs_type_boolean, 0, hs_player_has_cancel_input, NULL, 0
};

/* [491-494] Report whether any local player has looked up or down or turned left or right
   since the last action reset. The game records pitch and yaw before applying restrictions.
   Reversing direction records both directions. */
// @retail 0x2a9280
void __stdcall hs_player_has_looked_up(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_looked_up);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_looked_up_signature =
{
	_hs_type_boolean, 0, hs_player_has_looked_up, NULL, 0
};

// @retail 0x2a92b0
void __stdcall hs_player_has_looked_down(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_looked_down);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_looked_down_signature =
{
	_hs_type_boolean, 0, hs_player_has_looked_down, NULL, 0
};

// @retail 0x2a92e0
void __stdcall hs_player_has_turned_left(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_turned_left);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_turned_left_signature =
{
	_hs_type_boolean, 0, hs_player_has_turned_left, NULL, 0
};

// @retail 0x2a9310
void __stdcall hs_player_has_turned_right(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_turned_right);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_turned_right_signature =
{
	_hs_type_boolean, 0, hs_player_has_turned_right, NULL, 0
};

// [495, 496] Tests whether the game has recorded look or movement input since the last action reset.
// Any direction counts, even if the player later reversed it.
// @retail 0x2a9340
void __stdcall hs_player_has_looked(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = (g_player_control_globals->action_mask & k_script_look_mask) != 0;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_look_query_signature =
{
	_hs_type_boolean, 0, hs_player_has_looked, NULL, 0
};

// @retail 0x2a9370
void __stdcall hs_player_has_moved(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = (g_player_control_globals->action_mask & k_script_movement_mask) != 0;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_movement_query_signature =
{
	_hs_type_boolean, 0, hs_player_has_moved, NULL, 0
};

// [497, 498] Report whether Start or Back has been down for any local player since the last action reset.
// @retail 0x2a93a0
void __stdcall hs_player_has_pressed_start(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_pressed_start);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_pressed_start_signature =
{
	_hs_type_boolean, 0, hs_player_has_pressed_start, NULL, 0
};

// @retail 0x2a93d0
void __stdcall hs_player_has_pressed_back(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_pressed_back);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_pressed_back_signature =
{
	_hs_type_boolean, 0, hs_player_has_pressed_back, NULL, 0
};

real g_player_look_test_pitch = g_player_look_pitch_threshold;

/* [499, 500] Return true if the first local player's unit looks at least the threshold
   above or below the horizon, respectively (default 15 degrees).
   A missing player or unit gives zero pitch. */
// @retail 0x2a9400
void __stdcall hs_player_is_looking_up(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = player_control_get_look_pitch() >= g_player_look_test_pitch;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_looking_up_signature =
{
	_hs_type_boolean, 0, hs_player_is_looking_up, NULL, 0
};

// @retail 0x2a9430
void __stdcall hs_player_is_looking_down(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = -player_control_get_look_pitch() >= g_player_look_test_pitch;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_looking_down_signature =
{
	_hs_type_boolean, 0, hs_player_is_looking_down, NULL, 0
};

inline void flag_set(dword &flags, long bit, bool enabled)
{
	flags = enabled ? (flags | FLAG(bit)) : (flags & ~FLAG(bit));
}

// [501, 502] Lock both turns and force the sign of the pitch change. Up takes precedence over down.
// @retail 0x2a9470
void __stdcall hs_player_force_look_up(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	flag_set(globals->input_lock_mask, _script_turn_left_bit, true);
	flag_set(globals->input_lock_mask, _script_turn_right_bit, true);
	globals->action_mask |= FLAG((long)_script_force_look_up_bit);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_force_look_up_signature =
{
	_hs_type_void, 0, hs_player_force_look_up, NULL, 0
};

// @retail 0x2a94b0
void __stdcall hs_player_force_look_down(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	flag_set(globals->input_lock_mask, _script_turn_left_bit, true);
	flag_set(globals->input_lock_mask, _script_turn_right_bit, true);
	globals->action_mask |= FLAG((long)_script_force_look_down_bit);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_force_look_down_signature =
{
	_hs_type_void, 0, hs_player_force_look_down, NULL, 0
};

/* [503] Releases both horizontal directions. The action reset clears the forced vertical direction. */
// @retail 0x2a94f0
void __stdcall hs_player_unlock_turning(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	flag_set(globals->input_lock_mask, _script_turn_left_bit, false);
	flag_set(globals->input_lock_mask, _script_turn_right_bit, false);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_unlock_turning_signature =
{
	_hs_type_void, 0, hs_player_unlock_turning, NULL, 0
};

// [504, 505] Report whether any local player's look stick has pointed up or down since the last reset.
// The game records held input before look inversion.
// @retail 0x2a9520
void __stdcall hs_player_has_pushed_stick_up(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.was_stick_pushed_up);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_pushed_stick_up_signature =
{
	_hs_type_boolean, 0, hs_player_has_pushed_stick_up, NULL, 0
};

// @retail 0x2a9550
void __stdcall hs_player_has_pushed_stick_down(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = TEST_FIELD_BIT(g_player_control_globals->action_flags.was_stick_pushed_down);
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_player_has_pushed_stick_down_signature =
{
	_hs_type_boolean, 0, hs_player_has_pushed_stick_down, NULL, 0
};

/* [510] Returns the index of the loaded structure, or NONE if no structure is loaded. */
// @retail 0x2a95c0
void __stdcall hs_evaluate_current_bsp(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.short_integer = g_scenario_loaded_structure;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_current_bsp_signature =
{
	_hs_type_short_integer, 0, hs_evaluate_current_bsp, NULL, 0
};

/* Starts a screen fade to a solid color, converting 30 ticks per second to game ticks.
   In campaign, the opening color takes precedence until the first fade from a color. */
inline void screen_fade_to_color_start(real red, real green, real blue, short script_ticks)
{
	g_screen_fade_color.x = red;
	g_screen_fade_color.y = green;
	g_screen_fade_color.z = blue;
	g_camera_effects_globals->screen_fade_ticks =
		(short)game_seconds_to_ticks_round((real)script_ticks * k_seconds_per_script_tick);
	g_camera_effects_globals->screen_fade_holds_color = true;
	g_camera_effects_globals->screen_fade_start_time = g_game_time_globals->game_time;
}

/* [530] Blends from the initial game speed to the target over seconds of real time.
   Both speeds are limited to 0.2 through 5. An immediate change leaves a running blend intact. */
// @retail 0x2a95f0
void __stdcall hs_game_ramp_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		game_time_clock_blend_rates(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_speed_ramp_signature =
{
	_hs_type_void, 0, hs_game_ramp_speed, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

/* [552, 553] Fades from or to the supplied color in thirtieths of a second.
   In campaign, the scenario chooses the color until the first fade from a color. */
// @retail 0x2a9640
void __stdcall hs_screen_fade_from_color(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		screen_fade_from_color(arguments[0].real_value, arguments[3].short_integer,
			arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_fade_from_color_signature =
{
	_hs_type_void, 0, hs_screen_fade_from_color, NULL, 4,
	{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_short_integer }
};

// @retail 0x2a9690
void __stdcall hs_screen_fade_to_color(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		screen_fade_to_color_start(arguments[0].real_value, arguments[1].real_value,
			arguments[2].real_value, arguments[3].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_fade_to_color_signature =
{
	_hs_type_void, 0, hs_screen_fade_to_color, NULL, 4,
	{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_short_integer }
};

/* [554, 555] Starting a cutscene disables player control and AI speech and requests the letterbox.
   It marks projectiles for deletion except on distributed clients.
   Ending it enables control and speech and resets timed screen effects. */
// @retail 0x2a9740
void __stdcall hs_cutscene_begin(short function_index, long thread_index, bool initialize)
{
	cutscene_begin();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_begin_signature =
{
	_hs_type_void, 0, hs_cutscene_begin, NULL, 0
};

// @retail 0x2a9760
void __stdcall hs_cutscene_end(short function_index, long thread_index, bool initialize)
{
	cutscene_end();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_end_signature =
{
	_hs_type_void, 0, hs_cutscene_end, NULL, 0
};

/* [556, 557] Allow or block a player's revert to the last checkpoint. Ending the cutscene leaves the setting unchanged. */
// @retail 0x2a9780
void __stdcall hs_cutscene_allow_revert(short function_index, long thread_index, bool initialize)
{
	g_cutscene_globals->allows_player_revert = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_allow_revert_signature =
{
	_hs_type_void, 0, hs_cutscene_allow_revert, NULL, 0
};

// @retail 0x2a97a0
void __stdcall hs_cutscene_block_revert(short function_index, long thread_index, bool initialize)
{
	g_cutscene_globals->allows_player_revert = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_block_revert_signature =
{
	_hs_type_void, 0, hs_cutscene_block_revert, NULL, 0
};

/* [558, 559] Show or hide the black bars at the top and bottom of the cutscene.
   The first command lets the bars fade. The second sets the fade to its endpoint immediately. */
// @retail 0x2a97c0
void __stdcall hs_cutscene_set_letterbox(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_cutscene_globals->shows_letterbox = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_set_letterbox_signature =
{
	_hs_type_void, 0, hs_cutscene_set_letterbox, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2a9810
void __stdcall hs_cutscene_snap_letterbox(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool show_letterbox = arguments[0].boolean;
		s_cutscene_globals *state = g_cutscene_globals;
		state->shows_letterbox = show_letterbox;
		state->letterbox_fade = show_letterbox ? 1.0f : 0.0f;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_snap_letterbox_signature =
{
	_hs_type_void, 0, hs_cutscene_snap_letterbox, NULL, 1,
	{ _hs_type_boolean }
};

/* [560, 561] Show a cutscene title immediately or after a delay in seconds.
   A title is dropped when all four slots are occupied. */
// @retail 0x2a9870
void __stdcall hs_cutscene_show_title(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cutscene_title_show(arguments[0].short_integer, k_no_title_delay_seconds);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_show_title_signature =
{
	_hs_type_void, 0, hs_cutscene_show_title, NULL, 1,
	{ _hs_type_cutscene_title }
};

// @retail 0x2a98c0
void __stdcall hs_cutscene_schedule_title(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cutscene_title_show(arguments[0].short_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_schedule_title_signature =
{
	_hs_type_void, 0, hs_cutscene_schedule_title, NULL, 2,
	{ _hs_type_cutscene_title, _hs_type_real }
};

/* [562] Controls whether cutscene map loads skip spawning missing scenario objects. */
// @retail 0x2a9910
void __stdcall hs_cutscene_skip_object_placement(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_cutscene_globals->skips_object_placement = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_skip_placement_signature =
{
	_hs_type_void, 0, hs_cutscene_skip_object_placement, NULL, 1,
	{ _hs_type_boolean }
};

/* [563] Sets a subtitle for the requested seconds plus a 1.5-second fade.
   Missing or empty text leaves the current subtitle alone. */
// @retail 0x2a9960
void __stdcall hs_cutscene_show_subtitle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cutscene_subtitle_show(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_show_subtitle_signature =
{
	_hs_type_void, 0, hs_cutscene_show_subtitle, NULL, 2,
	{ _hs_type_string_id, _hs_type_real }
};

/* [566] Advances a running campaign or starts the multiplayer finish countdown.
   Recording progress requires a map ID and a profile file index. The campaign requests
   the next map, waits for the session leader's choice or requests the menu if none is available. */
// @retail 0x2a99b0
void __stdcall hs_game_finish(short function_index, long thread_index, bool initialize)
{
	game_finish();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_game_finish_signature =
{
	_hs_type_void, 0, hs_game_finish, NULL, 0
};

/* [567] Starts or stops the five-second revert countdown. It cannot restart while running.
   With both checkpoints selected, the fifth consecutive start less than eight seconds
   after the last save selects the older checkpoint. */
// @retail 0x2a99d0
void __stdcall hs_game_set_revert_countdown(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		game_revert_countdown_set(arguments[0].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_revert_countdown_signature =
{
	_hs_type_void, 0, hs_game_set_revert_countdown, NULL, 1,
	{ _hs_type_boolean }
};

/* [568] Requests a revert that keeps ordinary and cinematic music playing.
   It also keeps loops whose sound class uses separate front and rear effect levels. */
// @retail 0x2a9a10
void __stdcall hs_game_request_revert(short function_index, long thread_index, bool initialize)
{
	main_globals.revert_pending = true;
	main_globals.preserves_cinematic_music = true;
	main_globals.preserves_revert_sounds = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_game_request_revert_signature =
{
	_hs_type_void, 0, hs_game_request_revert, NULL, 0
};

/* [569] Returns true if the current game is a cooperative campaign. */
// @retail 0x2a9a30
void __stdcall hs_game_is_campaign_shared(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_current_game *game = g_current_game;
	result.boolean = game->game_mode == _game_mode_campaign_level && game->is_cooperative;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_game_shared_campaign_signature =
{
	_hs_type_boolean, 0, hs_game_is_campaign_shared, NULL, 0
};

// [570] Reports true when the current game's script_flag_570 option is set, in any game mode.
// The option defaults to false. Its purpose is unknown.
// @retail 0x2a9a70
void __stdcall hs_game_get_script_flag(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = g_current_game->script_flag_570;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_game_get_script_flag_signature =
{
	_hs_type_boolean, 0, hs_game_get_script_flag, NULL, 0
};

/* Advances the checkpoint sequence if the requested stage is later than the current one.
   Repeating the same stage leaves its timer and safety checks intact. */
inline void sequence_start_stage(long stage)
{
	if (g_checkpoint_sequence_globals.stage < stage)
	{
		g_checkpoint_sequence_globals.stage = stage;
		g_checkpoint_sequence_globals.retry_delay_ticks = 0;
		g_checkpoint_sequence_globals.start_time = g_game_time_globals->game_time;
		g_checkpoint_sequence_globals.safe_check_count = 0;
	}
}

/* [571] Switches lights on or off. Only a change starts the one-second transition
   for object functions. Flashlights can stay on through their grace period. */
// @retail 0x2a9aa0
void __stdcall hs_lights_set_switch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_light_globals *globals = g_light_globals;
		bool switched_on = arguments[0].boolean;
		if (globals->is_switched_on != switched_on)
		{
			globals->is_switched_on = switched_on;
			globals->switch_start_time = g_current_game && g_current_game->is_running ? g_game_time_globals->game_time : 0;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_lights_set_switch_signature =
{
	_hs_type_void, 0, hs_lights_set_switch, NULL, 1,
	{ _hs_type_boolean }
};

/* Queues a saved game file for loading by the main loop. The stored name is always terminated. */
inline void core_load_name(char const *name)
{
	main_globals.core_load_pending = true;
	strncpy(main_globals.core_file_name, name, sizeof(main_globals.core_file_name));
	main_globals.core_file_name[sizeof(main_globals.core_file_name) - 1] = 0;
}

/* [576, 577] Queues a saved game for loading. The default file is "core.bin".
   Scripts can also supply a name without the extension. */
// @retail 0x2a9b20
void __stdcall hs_game_load_default_core(short function_index, long thread_index, bool initialize)
{
	core_load_name("core");
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_load_default_core_signature =
{
	_hs_type_void, 0, hs_game_load_default_core, NULL, 0
};

// @retail 0x2a9b50
void __stdcall hs_game_load_named_core(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		core_load_name(arguments[0].string);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_load_named_core_signature =
{
	_hs_type_void, 0, hs_game_load_named_core, NULL, 1,
	{ _hs_type_string }
};

/* [585] Reports true if it is safe to save a checkpoint.
   The full safety check includes the cooldown and player state. */
// @retail 0x2a9bb0
void __stdcall hs_checkpoint_can_save(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = checkpoint_can_save();
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_checkpoint_can_save_signature =
{
	_hs_type_boolean, 0, hs_checkpoint_can_save, NULL, 0
};

/* [586] Reports whether projectiles or dead players block a checkpoint. True means neither does. */
// @retail 0x2a9bd0
void __stdcall hs_checkpoint_has_no_projectiles_or_dead_players(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	long projectile_index;
	result.boolean = !projectile_find_first(&projectile_index) &&
		!g_local_player_assignments->any_player_dead;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_checkpoint_no_projectiles_or_dead_players_signature =
{
	_hs_type_boolean, 0, hs_checkpoint_has_no_projectiles_or_dead_players, NULL, 0
};

/* [587] Reports whether combat leaves the checkpoint clear. It skips the cooldown and the player death test. */
// @retail 0x2a9c10
void __stdcall hs_checkpoint_is_combat_clear(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = checkpoint_is_combat_clear();
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_checkpoint_combat_check_signature =
{
	_hs_type_boolean, 0, hs_checkpoint_is_combat_clear, NULL, 0
};

/* [588-591] Request a checkpoint, cancel it, wait indefinitely for safety or skip safety checks.
   Normal and indefinite requests need three consecutive safe checks.
   These saves wait for cutscenes to end. The normal eight-second timeout keeps running. */
// @retail 0x2a9c30
void __stdcall hs_checkpoint_request(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(_checkpoint_stage_timed);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_request_signature =
{
	_hs_type_void, 0, hs_checkpoint_request, NULL, 0
};

// @retail 0x2a9c70
void __stdcall hs_checkpoint_cancel(short function_index, long thread_index, bool initialize)
{
	g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_cancel_signature =
{
	_hs_type_void, 0, hs_checkpoint_cancel, NULL, 0
};

// @retail 0x2a9c90
void __stdcall hs_checkpoint_wait_until_safe(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(_checkpoint_stage_wait_until_safe);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_wait_signature =
{
	_hs_type_void, 0, hs_checkpoint_wait_until_safe, NULL, 0
};

// @retail 0x2a9cd0
void __stdcall hs_checkpoint_force(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(_checkpoint_stage_forced);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_force_signature =
{
	_hs_type_void, 0, hs_checkpoint_force, NULL, 0
};

/* [592, 593] Report whether a checkpoint is pending or the current tick is the one restored by the last load.
   The first query returns true while the checkpoint sequence runs or a map save is requested. */
// @retail 0x2a9d10
void __stdcall hs_checkpoint_is_pending(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	bool pending = false;
	if (main_globals.save_map || g_checkpoint_sequence_globals.stage != _checkpoint_stage_idle)
		pending = true;
	result.boolean = pending;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_checkpoint_is_pending_signature =
{
	_hs_type_boolean, 0, hs_checkpoint_is_pending, NULL, 0
};

// @retail 0x2a9d40
void __stdcall hs_game_is_at_loaded_tick(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = g_game_state_globals.last_loaded_tick == g_game_time_globals->game_time;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_game_is_at_loaded_tick_signature =
{
	_hs_type_boolean, 0, hs_game_is_at_loaded_tick, NULL, 0
};

inline s_looping_sound_datum *looping_sound_get(long sound_index)
{
	return (s_looping_sound_datum *)g_object_looping_sounds->data + (sound_index & k_record_pool_index_mask);
}

inline void looping_sound_set_scale(long tag_index, real scale)
{
	if (tag_index != NONE)
	{
		long sound_index = looping_sound_find_by_tag(tag_index);
		if (sound_index != NONE)
		{
			s_looping_sound_datum *sound = looping_sound_get(sound_index);
			sound->scale = real_pin(scale, 0.0f, 1.0f);
		}
	}
}

/* [595] Requests the first chunk of a sound's data so that it can start before the rest is loaded.
   Only the first variation in the first pitch range gets the request. Playback can choose another. */
// @retail 0x2a9d70
void __stdcall hs_sound_request_first_chunk(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_definition_request_first_chunk(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_preload_signature =
{
	_hs_type_void, 0, hs_sound_request_first_chunk, NULL, 1,
	{ _hs_type_sound }
};

/* [597-599] Play a sound once, optionally using an object as its source.
   The label selects playback settings. The choice of sound variation, called a permutation, is separate.
   Explicit gains are converted to decibels but ignored by playback. */
// @retail 0x2a9e00
void __stdcall hs_sound_play_impulse(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_play_permutation(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].real_value,
			g_sound_source_default_gain, g_sound_source_default_gain, NONE, k_no_duration_address);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_play_impulse_signature =
{
	_hs_type_void, 0, hs_sound_play_impulse, NULL, 3,
	{ _hs_type_sound, _hs_type_object, _hs_type_real }
};

// @retail 0x2a9e60
void __stdcall hs_sound_play_with_gains(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		struct
		{
			long first_decibel_bits;
			long second_decibel_bits;
		} gains;
		gains.second_decibel_bits = sound_gain_to_decibels(arguments[4].real_value);
		gains.first_decibel_bits = sound_gain_to_decibels(arguments[3].real_value);
		sound_impulse_slot_play_permutation(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].real_value,
			gains.first_decibel_bits, gains.second_decibel_bits, NONE, k_no_duration_address);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_impulse_gains_signature =
{
	_hs_type_void, 0, hs_sound_play_with_gains, NULL, 5,
	{ _hs_type_sound, _hs_type_object, _hs_type_real, _hs_type_real,
	  _hs_type_real }
};

// @retail 0x2a9ed0
void __stdcall hs_sound_play_labeled_impulse(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_play_permutation(arguments[0].long_integer, arguments[1].long_integer,
			arguments[2].real_value,
			g_sound_source_default_gain, g_sound_source_default_gain, arguments[3].long_integer, k_no_duration_address);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_labeled_impulse_signature =
{
	_hs_type_void, 0, hs_sound_play_labeled_impulse, NULL, 4,
	{ _hs_type_sound, _hs_type_object, _hs_type_real, _hs_type_string_id }
};

/* [600-602] Return impulse time left in thirtieths of a second, zero if absent or expired.
   Timing starts at slot acquisition even if playback fails. Duration comes from a valid
   tag, the script in the same units, or the slot's permutation (full tag if unspecified). */
// @retail 0x2a9f30
void __stdcall hs_sound_time_left(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, sound_impulse_tag_time_left(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_sound_time_left_signature =
{
	_hs_type_long_integer, 0, hs_sound_time_left, NULL, 1,
	{ _hs_type_sound }
};

// @retail 0x2a9f70
void __stdcall hs_sound_interval_remaining(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long duration_in_thirtieths = arguments[1].long_integer;
		long sound_tag_index = arguments[0].long_integer;
		long ticks = sound_impulse_get_remaining_ticks(sound_tag_index, duration_in_thirtieths);
		long script_ticks = real_to_long((real)ticks * g_game_time_globals->seconds_per_tick * k_script_ticks_per_second);
		hs_thread_return_value(thread_index, script_ticks);
	}
}

extern s_hs_builtin_signature const g_hs_sound_interval_remaining_signature =
{
	_hs_type_long_integer, 0, hs_sound_interval_remaining, NULL, 2,
	{ _hs_type_sound, _hs_type_long_integer }
};

// @retail 0x2a9fe0
void __stdcall hs_sound_permutation_time_left(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, sound_impulse_permutation_time_left(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_sound_permutation_time_signature =
{
	_hs_type_long_integer, 0, hs_sound_permutation_time_left, NULL, 1,
	{ _hs_type_sound }
};

/* [603] Frees the tag's slot and requests a fade only for a playing one-shot sound.
   The slot can also name an animation unit. */
// @retail 0x2aa020
void __stdcall hs_sound_end_tagged(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_fade_and_release(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_end_impulse_signature =
{
	_hs_type_void, 0, hs_sound_end_tagged, NULL, 1,
	{ _hs_type_sound }
};

/* [604] Plays a sound by the first assigned local player's active camera.
   Requires a local player. The angle runs left from forward in degrees.
   The fixed position uses the sound or class minimum distance times the camera scale. */
// @retail 0x2aa060
void __stdcall hs_sound_play_at_angle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_play_at_camera_angle(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_angular_playback_signature =
{
	_hs_type_void, 0, hs_sound_play_at_angle, NULL, 3,
	{ _hs_type_sound, _hs_type_real, _hs_type_real }
};

/* [606-608] Start a looping sound, stop it normally or stop it quickly.
   Starting one first requests a normal stop for the active loop with the same tag.
   Music on any normal track detaches the whole loop from the object.
   Quick stop requests a ten-millisecond fade unless a fade is already set. */
// @retail 0x2aa0f0
void __stdcall hs_looping_sound_start(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_start_by_tag(arguments[0].long_integer, arguments[1].long_integer, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_start_signature =
{
	_hs_type_void, 0, hs_looping_sound_start, NULL, 3,
	{ _hs_type_looping_sound, _hs_type_object, _hs_type_real }
};

// @retail 0x2aa140
void __stdcall hs_looping_sound_request_normal_loop_end(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_stop_by_tag(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_stop_signature =
{
	_hs_type_void, 0, hs_looping_sound_request_normal_loop_end, NULL, 1,
	{ _hs_type_looping_sound }
};

// @retail 0x2aa180
void __stdcall hs_looping_sound_stop_quickly(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_stop_tag_quickly(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_fadeout_signature =
{
	_hs_type_void, 0, hs_looping_sound_stop_quickly, NULL, 1,
	{ _hs_type_looping_sound }
};

// [609, 610] Set the scale (0 through 1) or switch between normal and alternate
// tracks for the first active loop with this tag.
// @retail 0x2aa1c0
void __stdcall hs_looping_sound_set_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_set_scale(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_scale_signature =
{
	_hs_type_void, 0, hs_looping_sound_set_scale, NULL, 2,
	{ _hs_type_looping_sound, _hs_type_real }
};

inline void looping_sound_set_alternate_tracks(long tag_index, bool use_alternate)
{
	if (tag_index != NONE)
	{
		long sound_index = looping_sound_find_by_tag(tag_index);
		if (sound_index != NONE)
		{
			word *flags = &looping_sound_get(sound_index)->flags;
			SET_FLAG(*flags, (long)_object_looping_sound_alternate_bit, use_alternate);
		}
	}
}

// @retail 0x2aa240
void __stdcall hs_looping_sound_set_alternate(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_set_alternate_tracks(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_alternate_signature =
{
	_hs_type_void, 0, hs_looping_sound_set_alternate, NULL, 2,
	{ _hs_type_looping_sound, _hs_type_boolean }
};

// Fades matching sound classes over the given number of script ticks.
// The driver limits the target to -64 through 0 decibels. Zero ticks applies it immediately.
// A negative duration applies it on the next update with positive elapsed time.
inline void sound_classes_fade_script_ticks(char const *name, real target_decibels, short ticks)
{
	// sound_classes_fade_by_name takes the target decibels as raw bits in a long.
	real *target_decibels_reference = &target_decibels;
	sound_classes_fade_by_name(name, *(long *)target_decibels_reference, (real)ticks * k_seconds_per_script_tick);
}

/* [615, 616] Fade sound classes whose names contain the text. Empty text matches all named classes.
   Targets use linear gain and decibels, respectively. Durations use 30 ticks per second. */
// @retail 0x2aa2c0
void __stdcall hs_sound_class_fade_gain(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long decibel_bits = sound_gain_to_decibels(arguments[1].real_value);
		sound_classes_fade_script_ticks(arguments[0].string, *(real *)&decibel_bits, arguments[2].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_class_gain_signature =
{
	_hs_type_void, 0, hs_sound_class_fade_gain, NULL, 3,
	{ _hs_type_string, _hs_type_real, _hs_type_short_integer }
};

// @retail 0x2aa330
void __stdcall hs_sound_class_fade_decibels(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_classes_fade_script_ticks(arguments[0].string, arguments[1].real_value, arguments[2].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_class_decibels_signature =
{
	_hs_type_void, 0, hs_sound_class_fade_decibels, NULL, 3,
	{ _hs_type_string, _hs_type_real, _hs_type_short_integer }
};

/* [617] Controls whether ambience can lower the volume of sound classes whose names
   contain the text (ducking). Empty text matches all named classes. */
// @retail 0x2aa3a0
void __stdcall hs_sound_class_set_ducking(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_classes_set_ducking(arguments[0].string, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_class_ducking_signature =
{
	_hs_type_void, 0, hs_sound_class_set_ducking, NULL, 2,
	{ _hs_type_string, _hs_type_boolean }
};

/* [619] Starts the script sound track at scale 1 for a recognized playback label,
   even without settings or a companion effect. The supplied scale is ignored.
   An empty or unknown label leaves the track alone. */
// @retail 0x2aa3f0
void __stdcall hs_sound_effect_start(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_effect_start_script_track(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_effect_start_signature =
{
	_hs_type_void, 0, hs_sound_effect_start, NULL, 2,
	{ _hs_type_string_id, _hs_type_real }
};

/* [620] Changes the scale only if the active script track has the supplied label.
   The track layout is private to sound_effect_tracks.cpp. The view skips the damage track. */
// @retail 0x2aa430
void __stdcall hs_sound_effect_set_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_script_sound_track_view *state = (s_script_sound_track_view *)g_sound_effect_tracks;
		if (state->is_script_track_active && state->script_label == arguments[0].long_integer)
			state->script_scale = arguments[1].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_effect_scale_signature =
{
	_hs_type_void, 0, hs_sound_effect_set_scale, NULL, 2,
	{ _hs_type_string_id, _hs_type_real }
};

/* [621] Turns fixed motion on or off for the vehicle.
   Fixed motion skips the usual physics update for that vehicle type.
   Changing the setting rebuilds the bodies if the vehicle has a physics component. */
// @retail 0x2aa480
void __stdcall hs_vehicle_set_fixed_motion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		vehicle_set_fixed_motion(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_fixed_motion_signature =
{
	_hs_type_void, 0, hs_vehicle_set_fixed_motion, NULL, 2,
	{ _hs_type_vehicle, _hs_type_boolean }
};

// [622] Returns the vehicle's script_query_value field, or zero if there is no vehicle.
// Detaching vehicle physics clears the field.
// @retail 0x2aa4c0
void __stdcall hs_vehicle_get_script_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long vehicle_index = arguments[0].long_integer;
		long result = 0;
		if (vehicle_index != NONE)
			result = ((s_script_vehicle *)object_get(vehicle_index))->script_query_value;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_get_script_value_signature =
{
	_hs_type_long_integer, 0, hs_vehicle_get_script_value, NULL, 1,
	{ _hs_type_vehicle }
};

// [623] Requests a biped's death without the normal damage reaction. Wakes the biped
// and marks a lethal hit so ragdoll motion need not wait for animation events.
// @retail 0x2aa520
void __stdcall hs_biped_request_ragdoll_death(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		if (unit_index != NONE)
		{
			s_object_common_datum *object = (s_object_common_datum *)object_try_get(unit_index, k_object_biped_flag);
			if (object)
			{
				word *flags = &object->vitality_flags_word;
				*flags |= FLAG((long)_vitality_request_silent_death_bit);
				((s_script_unit_flags *)object)->hit_on_lethal_region = true;
				object_wake_with_parents(unit_index);
			}
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_biped_ragdoll_death_signature =
{
	_hs_type_void, 0, hs_biped_request_ragdoll_death, NULL, 1,
	{ _hs_type_unit }
};

/* [624] Fades the whole HUD to the target opacity. Zero seconds changes it immediately.
   The HUD rounds any other duration to game ticks and uses at least one tick. */
// @retail 0x2aa590
void __stdcall hs_hud_fade(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		new_hud_fade_start(arguments[0].real_value, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_fade_signature =
{
	_hs_type_void, 0, hs_hud_fade, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

/* [625-627] Show or hide the HUD, tutorials or messages and return the setting just applied.
   Disabling messages pauses timed messages and prompt aging. Ordinary messages still age. */
// @retail 0x2aa5e0
void __stdcall hs_hud_set_visible(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool visible = arguments[0].boolean;
		g_new_hud_state->is_visible = visible;
		result.boolean = visible;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_hud_visibility_signature =
{
	_hs_type_boolean, 0, hs_hud_set_visible, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2aa640
void __stdcall hs_hud_enable_tutorials(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool enabled = arguments[0].boolean;
		g_hud_visibility_flags->tutorials_enabled = enabled;
		result.boolean = enabled;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_hud_enable_tutorials_signature =
{
	_hs_type_boolean, 0, hs_hud_enable_tutorials, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2aa6a0
void __stdcall hs_hud_enable_messages(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool enabled = arguments[0].boolean;
		g_hud_visibility_flags->draw_messages = enabled;
		result.boolean = enabled;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_hud_enable_messages_signature =
{
	_hs_type_boolean, 0, hs_hud_enable_messages, NULL, 1,
	{ _hs_type_boolean }
};

/* [628, 629] Enabling the tutorial highlight starts the timer once.
   The restart command only works while the highlight is on. */
// @retail 0x2aa700
void __stdcall hs_hud_set_tutorial_highlight(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool enabled = arguments[0].boolean;
		s_hud_state *hud = g_hud_state;
		if (enabled && !hud->is_tutorial_highlighted)
			hud->highlight_start_time = g_game_time_globals->game_time;
		hud->is_tutorial_highlighted = enabled;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_tutorial_highlight_signature =
{
	_hs_type_void, 0, hs_hud_set_tutorial_highlight, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2aa770
void __stdcall hs_hud_restart_tutorial_highlight(short function_index, long thread_index, bool initialize)
{
	s_hud_state *hud = g_hud_state;
	if (hud->is_tutorial_highlighted)
		hud->highlight_start_time = g_game_time_globals->game_time;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_highlight_restart_signature =
{
	_hs_type_void, 0, hs_hud_restart_tutorial_highlight, NULL, 0
};

/* [630-632] Show the script's hint in place of the usual one, choose its text or allow hints at all.
   The three settings are independent. */
// @retail 0x2aa7a0
void __stdcall hs_hud_override_hint(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_player_hint_globals->is_hint_overridden = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_hint_override_signature =
{
	_hs_type_void, 0, hs_hud_override_hint, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2aa7f0
void __stdcall hs_hud_set_hint_text(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_player_hint_globals->scripted_hint_string_id = arguments[0].long_integer;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_hint_text_signature =
{
	_hs_type_void, 0, hs_hud_set_hint_text, NULL, 1,
	{ _hs_type_string_id }
};

// @retail 0x2aa840
void __stdcall hs_hud_enable_hints(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_player_hint_globals->hints_enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_enable_hints_signature =
{
	_hs_type_void, 0, hs_hud_enable_hints, NULL, 1,
	{ _hs_type_boolean }
};

inline void camera_shake_set_distance(real distance_x, real distance_y, real distance_z)
{
	s_camera_effects_globals *state = g_camera_effects_globals;
	state->shake_distance.x = distance_x;
	state->shake_distance.y = distance_y;
	state->shake_distance.z = distance_z;
}

/* [633-635] Request the light or camouflage button hint or the crouch hint for all local players.
   The priority button hint takes precedence only on the first tick it qualifies. */
// @retail 0x2aa890
void __stdcall hs_hud_request_toggle_hint(short function_index, long thread_index, bool initialize)
{
	player_hint_request_toggle_button();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_toggle_hint_signature =
{
	_hs_type_void, 0, hs_hud_request_toggle_hint, NULL, 0
};

// @retail 0x2aa8b0
void __stdcall hs_hud_request_crouch_hint(short function_index, long thread_index, bool initialize)
{
	player_hint_request_crouch();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_crouch_hint_signature =
{
	_hs_type_void, 0, hs_hud_request_crouch_hint, NULL, 0
};

// @retail 0x2aa8d0
void __stdcall hs_hud_prioritize_toggle_hint(short function_index, long thread_index, bool initialize)
{
	player_hint_prioritize_toggle_button();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_priority_hint_signature =
{
	_hs_type_void, 0, hs_hud_prioritize_toggle_hint, NULL, 0
};

/* Adds or updates a waypoint for the local player controlling the unit, if any. */
inline void unit_activate_nav_point(short navpoint_index, long unit_index,
	short is_object, long target_index, real vertical_offset)
{
	long player_index = unit_get_player_index(unit_index);
	if (player_index != NONE)
		hud_nav_set_player_waypoint(player_index, navpoint_index, is_object, target_index, vertical_offset);
}

inline void unit_deactivate_nav_point(long unit_index, short is_object, long target_index)
{
	long player_index = unit_get_player_index(unit_index);
	if (player_index != NONE)
		hud_nav_remove_player_waypoint(player_index, is_object, target_index);
}

/* [636-639] Mark a cutscene flag or object for a local player or team. The last value offsets the height.
   Each local player has four slots. A repeated target keeps its slot.
   On PC, marks for either original campaign player also go to that player's extra partner. */
// @retail 0x2aa8f0
void __stdcall hs_player_mark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real vertical_offset = arguments[3].real_value;
		short cutscene_flag_index = arguments[2].short_integer;
		short navpoint_index = arguments[0].short_integer;
		long unit_index = arguments[1].long_integer;
		long player_index = unit_get_player_index(unit_index);
		if (player_index != NONE)
			hud_nav_set_player_waypoint(player_index, navpoint_index, false, cutscene_flag_index, vertical_offset);
		PORT_ONLY(unit_activate_nav_point(navpoint_index, campaign_script_partner(unit_index),
			false, cutscene_flag_index, vertical_offset);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_mark_flag_signature =
{
	_hs_type_void, 0, hs_player_mark_flag, NULL, 4,
	{ _hs_type_navpoint, _hs_type_unit, _hs_type_cutscene_flag, _hs_type_real }
};

// @retail 0x2aa970
void __stdcall hs_player_mark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_activate_nav_point(arguments[0].short_integer, arguments[1].long_integer, true,
			arguments[2].long_integer, arguments[3].real_value);
		PORT_ONLY(unit_activate_nav_point(arguments[0].short_integer, campaign_script_partner(arguments[1].long_integer),
			true, arguments[2].long_integer, arguments[3].real_value);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_mark_object_signature =
{
	_hs_type_void, 0, hs_player_mark_object, NULL, 4,
	{ _hs_type_navpoint, _hs_type_unit, _hs_type_object, _hs_type_real }
};

// @retail 0x2aa9f0
void __stdcall hs_team_mark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_set_team_waypoint(arguments[0].short_integer, arguments[1].short_integer,
			false, arguments[2].short_integer, arguments[3].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_mark_flag_signature =
{
	_hs_type_void, 0, hs_team_mark_flag, NULL, 4,
	{ _hs_type_navpoint, _hs_type_team, _hs_type_cutscene_flag, _hs_type_real }
};

// @retail 0x2aaa50
void __stdcall hs_team_mark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_set_team_waypoint(arguments[0].short_integer, arguments[1].short_integer, true, arguments[2].long_integer,
			arguments[3].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_mark_object_signature =
{
	_hs_type_void, 0, hs_team_mark_object, NULL, 4,
	{ _hs_type_navpoint, _hs_type_team, _hs_type_object, _hs_type_real }
};

/* [640-643] Remove a local player's or team's waypoint. Both the target and its kind must match.
   On PC, removing either original campaign player's mark also removes the extra partner's mark. */
// @retail 0x2aaab0
void __stdcall hs_player_unmark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0].long_integer;
		short cutscene_flag_index = arguments[1].short_integer;
		long player_index = unit_get_player_index(unit_index);
		if (player_index != NONE)
			hud_nav_remove_player_waypoint(player_index, false, cutscene_flag_index);
		PORT_ONLY(unit_deactivate_nav_point(campaign_script_partner(unit_index), false, cutscene_flag_index);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_unmark_flag_signature =
{
	_hs_type_void, 0, hs_player_unmark_flag, NULL, 2,
	{ _hs_type_unit, _hs_type_cutscene_flag }
};

// @retail 0x2aab10
void __stdcall hs_player_unmark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_deactivate_nav_point(arguments[0].long_integer, true, arguments[1].long_integer);
		PORT_ONLY(unit_deactivate_nav_point(campaign_script_partner(arguments[0].long_integer),
			true, arguments[1].long_integer);)
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_unmark_object_signature =
{
	_hs_type_void, 0, hs_player_unmark_object, NULL, 2,
	{ _hs_type_unit, _hs_type_object }
};

// @retail 0x2aab70
void __stdcall hs_team_unmark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_remove_team_waypoint(arguments[0].short_integer, false, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_unmark_flag_signature =
{
	_hs_type_void, 0, hs_team_unmark_flag, NULL, 2,
	{ _hs_type_team, _hs_type_cutscene_flag }
};

// @retail 0x2aabc0
void __stdcall hs_team_unmark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_remove_team_waypoint(arguments[0].short_integer, true, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_unmark_object_signature =
{
	_hs_type_void, 0, hs_team_unmark_object, NULL, 2,
	{ _hs_type_team, _hs_type_object }
};

/* [651, 652] Set how far the camera moves or turns during a shake.
   The first command stores its arguments in X, Y and Z order.
   The camera applies them along Y, X and Z, respectively.
   Rotation takes yaw, pitch and roll in degrees. */
// @retail 0x2aac10
void __stdcall hs_camera_shake_set_translation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_shake_set_distance(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_translation_signature =
{
	_hs_type_void, 0, hs_camera_shake_set_translation, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

inline void camera_shake_set_angles(real yaw, real pitch, real roll)
{
	g_camera_effects_globals->shake_angles[0] = yaw * DEGREES_TO_RADIANS;
	g_camera_effects_globals->shake_angles[1] = pitch * DEGREES_TO_RADIANS;
	g_camera_effects_globals->shake_angles[2] = roll * DEGREES_TO_RADIANS;
}

// @retail 0x2aac70
void __stdcall hs_camera_shake_set_rotation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_shake_set_angles(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_rotation_signature =
{
	_hs_type_void, 0, hs_camera_shake_set_rotation, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

inline void rumble_set_shake_motors(real left_motor, real right_motor)
{
	g_rumble_state->shake_left_motor = left_motor;
	g_rumble_state->shake_right_motor = right_motor;
}

/* [653] Sets how hard the left and right controller motors run during camera shake. */
// @retail 0x2aace0
void __stdcall hs_camera_shake_set_rumble(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		rumble_set_shake_motors(arguments[0].real_value, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_rumble_signature =
{
	_hs_type_void, 0, hs_camera_shake_set_rumble, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

// Starts a shake that grows to the given strength over the given seconds.
// The strength stays in its raw bits, which the camera reads back as a real.
inline void camera_shake_start_fade_in(long strength_bits, real seconds)
{
	g_camera_effects_globals->shake_strength = strength_bits;
	short ticks = (short)game_seconds_to_ticks_round(seconds);
	g_camera_effects_globals->is_shake_fading_out = false;
	g_camera_effects_globals->is_shake_active = true;
	g_camera_effects_globals->shake_fade_ticks_left = ticks;
	g_camera_effects_globals->shake_fade_duration_ticks = ticks;
}

/* [654, 655] Fade a camera shake in or out. The camera clamps the strength to 0 through 1
   after applying the fade.
   Both fades take seconds and run in game ticks.
   Finishing the fade-out clears the rumble scale and both motor settings. */
// @retail 0x2aad30
void __stdcall hs_camera_shake_fade_in(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_shake_start_fade_in(arguments[0].long_integer, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_start_signature =
{
	_hs_type_void, 0, hs_camera_shake_fade_in, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

// @retail 0x2aadb0
void __stdcall hs_camera_shake_fade_out(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short ticks = (short)game_seconds_to_ticks_round(arguments[0].real_value);
		s_camera_effects_globals *state = g_camera_effects_globals;
		state->shake_fade_ticks_left = ticks;
		state->shake_fade_duration_ticks = ticks;
		state->shake_flags |= FLAG((long)_camera_shake_fading_out_bit);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_stop_signature =
{
	_hs_type_void, 0, hs_camera_shake_fade_out, NULL, 1,
	{ _hs_type_real }
};

/* [664-666] Clear all local message queues, select a tutorial message or start a timed message.
   Clearing leaves prompts, event lines, tutorials and timed messages alone.
   Tutorials must be enabled. A timed entry needs a clear flag. Its countdown includes the fade. */
// @retail 0x2aae20
void __stdcall hs_hud_clear_messages(short function_index, long thread_index, bool initialize)
{
	hud_messages_clear_all();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_clear_messages_signature =
{
	_hs_type_void, 0, hs_hud_clear_messages, NULL, 0
};

// @retail 0x2aae40
void __stdcall hs_hud_set_tutorial(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_set_tutorial_message(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_set_tutorial_signature =
{
	_hs_type_void, 0, hs_hud_set_tutorial, NULL, 1,
	{ _hs_type_hud_message }
};

// @retail 0x2aae90
void __stdcall hs_hud_start_message(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_start_timed_message(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_start_message_signature =
{
	_hs_type_void, 0, hs_hud_start_message, NULL, 1,
	{ _hs_type_hud_message }
};

/* [667, 668] Start the HUD countdown or set its separate secondary time.
   Both times use minutes and seconds. Starting the countdown also enables and unpauses it. */
// @retail 0x2aaee0
void __stdcall hs_hud_start_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_timer_start(arguments[0].short_integer, arguments[1].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_start_signature =
{
	_hs_type_void, 0, hs_hud_start_timer, NULL, 2,
	{ _hs_type_short_integer, _hs_type_short_integer }
};

// @retail 0x2aaf30
void __stdcall hs_hud_set_secondary_time(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short minutes = arguments[0].short_integer;
		short seconds = arguments[1].short_integer;
		g_hud_state->secondary_ticks =
			(short)((minutes * k_seconds_per_minute + seconds) * g_game_time_globals->ticks_per_second);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_secondary_time_signature =
{
	_hs_type_void, 0, hs_hud_set_secondary_time, NULL, 2,
	{ _hs_type_short_integer, _hs_type_short_integer }
};

__forceinline void place_hud_timer(short offset_x, short offset_y, short corner)
{
	g_hud_state->offset_x = offset_x;
	g_hud_state->offset_y = offset_y;
	g_hud_state->timer_corner = PIN(corner, 0, k_last_timer_corner);
}

/* [669] Offsets the timer from one of five positions. The position index clamps to 0 through 4.
   In order, they are top left, top right, bottom left, bottom right and center. */
// @retail 0x2aaf90
void __stdcall hs_hud_position_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		place_hud_timer(arguments[0].short_integer, arguments[1].short_integer, arguments[2].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_position_signature =
{
	_hs_type_void, 0, hs_hud_position_timer, NULL, 3,
	{ _hs_type_short_integer, _hs_type_short_integer, _hs_type_hud_corner }
};

/* [670] Enables or disables the HUD countdown without changing its pause state. */
// @retail 0x2ab010
void __stdcall hs_hud_enable_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_hud_state->is_timer_enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_enable_signature =
{
	_hs_type_void, 0, hs_hud_enable_timer, NULL, 1,
	{ _hs_type_boolean }
};

/* [671] Pauses or resumes the countdown without changing the start time.
   For a positive count, pause subtracts and resume adds all ticks since the start, even paused ticks.
   Repeating the request adjusts the count again if still positive. */
// @retail 0x2ab060
void __stdcall hs_hud_pause_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_timer_set_paused(arguments[0].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_pause_signature =
{
	_hs_type_void, 0, hs_hud_pause_timer, NULL, 1,
	{ _hs_type_boolean }
};

/* Returns the duration minus the elapsed game ticks.
   The result can go below zero when the timer runs past its duration. */
static inline short hud_timer_ticks_left(const s_hud_timer_view *timer)
{
	return timer->timer_ticks - (short)(g_game_time_globals->game_time - timer->timer_start_time);
}

/* [672] Reports the time left on the HUD countdown in ticks at 30 per second.
   A disabled countdown gives zero. A result of NONE passes through unchanged. */
// @retail 0x2ab0a0
void __stdcall hs_hud_timer_remaining(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hud_state *hud = g_hud_state;
	short ticks = 0;
	// While paused, timer_ticks already holds the remaining time.
	if (hud->is_timer_enabled)
	{
		ticks = hud->timer_ticks;
		if (ticks != NONE && !hud->is_timer_paused)
			ticks = hud_timer_ticks_left((s_hud_timer_view const *)&hud->timer_start_time);
	}
	long script_ticks;
	if (ticks == NONE)
		script_ticks = NONE;
	else
	{
		long rounded = real_to_long((real)ticks * g_game_time_globals->seconds_per_tick * k_script_ticks_per_second);
		script_ticks = rounded;
	}
	result.short_integer = (short)script_ticks;
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_hud_timer_remaining_signature =
{
	_hs_type_short_integer, 0, hs_hud_timer_remaining, NULL, 0
};

/* [68] Finishes a void script call without evaluating arguments, even when the signature lists them.
   It passes zero to hs_thread_return_value to finish the call.
   This evaluator serves 297 entries. */
// @retail 0x2ab130
void __stdcall hs_evaluate_no_operation(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_no_operation_68_signature =
{
	_hs_type_void, 0, hs_evaluate_no_operation, NULL, 0
};

/* [704] Sets the scale of one of four screen effect channels. Indices outside 0 through 3 have no effect.
   No code in src/ reads channel_scales, so what the channels control is unknown.
   Color calculations use a separate array. */
// @retail 0x2ab140
void __stdcall hs_effect_set_channel_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short index = arguments[0].short_integer;
		s_timed_effect_globals *globals = g_timed_effect_globals;
		if (globals)
		{
			if (index >= 0 && index < (long)NUMBEROF(globals->channel_scales))
				globals->channel_scales[index] = arguments[1].real_value;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_channel_scale_signature =
{
	_hs_type_void, 0, hs_effect_set_channel_scale, NULL, 2,
	{ _hs_type_short_integer, _hs_type_real }
};

/* [705] Enables the screen effect. First use or a true argument clears the parameters. */
// @retail 0x2ab1a0
void __stdcall hs_effect_begin(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
		if (globals)
		{
			if (arguments[0].boolean || !globals->is_initialized)
			{
				memset(globals->current_parameters, 0, sizeof(globals->current_parameters));
				globals->is_initialized = true;
			}
			globals->is_enabled = true;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_begin_signature =
{
	_hs_type_void, 0, hs_effect_begin, NULL, 1,
	{ _hs_type_boolean }
};

/* [706] Sets the focus distance to at least zero and starts near and far blur transitions.
   Each takes an initial value, a target and a duration in seconds.
   A negative duration skips only that transition. */
// @retail 0x2ab210
void __stdcall hs_effect_start_depth_blur(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_depth_blur(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value,
			arguments[3].real_value, arguments[4].real_value, arguments[5].real_value, arguments[6].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_depth_blur_signature =
{
	_hs_type_void, 0, hs_effect_start_depth_blur, NULL, 7,
	{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real,
	  _hs_type_real, _hs_type_real, _hs_type_real }
};

/* Schedules a fade of the saved frame. The exponent controls how quickly the blend changes. */
inline void timed_effect_start_fade(real seconds, real exponent)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;
	if (globals)
	{
		globals->fade_start_pending = true;
		globals->fade_exponent = exponent;
		globals->fade_start_time = (real)g_frame_parameters.time;
		globals->fade_end_time = globals->fade_start_time + seconds;
	}
}

/* [707, 708] Schedule a fade from a screen copy over the given seconds on the frame clock.
   The first enabled update with positive strength requests the copy. Failure resets all timed effects.
   The exponent defaults to 1 and has a minimum of zero. */
// @retail 0x2ab270
void __stdcall hs_effect_fade_saved_frame(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_fade(arguments[0].real_value, k_default_frame_fade_exponent);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_frame_fade_signature =
{
	_hs_type_void, 0, hs_effect_fade_saved_frame, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ab2f0
void __stdcall hs_effect_fade_with_exponent(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_fade(arguments[0].real_value, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_fade_exponent_signature =
{
	_hs_type_void, 0, hs_effect_fade_with_exponent, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

// [709] Clears all timed effects, including channel scales and gamma, and marks any screen copy for release.
// @retail 0x2ab370
void __stdcall hs_effect_reset(short function_index, long thread_index, bool initialize)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;
	if (globals)
	{
		memset(globals, 0, sizeof(*globals));
		if (g_render_targets[_render_target_screen_copy].data &&
			!g_render_targets[_render_target_screen_copy].is_pending_release)
			g_render_targets[_render_target_screen_copy].is_pending_release = true;
	}
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_effect_reset_signature =
{
	_hs_type_void, 0, hs_effect_reset, NULL, 0
};

/* [710, 711] Set the camera's near or far clipping distance.
   Only a positive distance overrides the usual limit. */
// @retail 0x2ab3b0
void __stdcall hs_effect_set_near_depth(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_timed_effect_globals *globals = g_timed_effect_globals;
		if (globals)
			globals->near_clip_distance = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_near_depth_signature =
{
	_hs_type_void, 0, hs_effect_set_near_depth, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ab400
void __stdcall hs_effect_set_far_depth(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_timed_effect_globals *globals = g_timed_effect_globals;
		if (globals)
			globals->far_clip_distance = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_far_depth_signature =
{
	_hs_type_void, 0, hs_effect_set_far_depth, NULL, 1,
	{ _hs_type_real }
};

inline void timed_effect_start_blend(real initial_value, real target_value, real seconds)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;
	if (globals)
	{
		globals->blend_requested = true;
		globals->blend_start_time = (real)g_frame_parameters.time;
		globals->initial_blend_value = initial_value;
		globals->target_blend_value = target_value;
		globals->blend_end_time = (real)(seconds + g_frame_parameters.time);
	}
}

/* [712] Requests a blend between two values over the given seconds on the frame clock.
   What the blend affects is unknown. */
// @retail 0x2ab450
void __stdcall hs_effect_start_blend(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_blend(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_start_blend_signature =
{
	_hs_type_void, 0, hs_effect_start_blend, NULL, 3,
	{ _hs_type_real, _hs_type_real, _hs_type_real }
};

/* [713, 714] Select and enable a bitmap or set the enable flag even without a selection.
   Selection requires a tag of the kind _bitmap_kind_timed_effect with at least one image.
   NONE or an unsuitable tag changes nothing. */
// @retail 0x2ab4e0
void __stdcall hs_effect_set_bitmap(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_set_bitmap(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_set_bitmap_signature =
{
	_hs_type_void, 0, hs_effect_set_bitmap, NULL, 1,
	{ _hs_type_bitmap }
};

// @retail 0x2ab520
void __stdcall hs_effect_enable_bitmap(short function_index, long thread_index, bool initialize)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;
	if (globals)
		globals->bitmap_enabled = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_effect_enable_bitmap_signature =
{
	_hs_type_void, 0, hs_effect_enable_bitmap, NULL, 0
};

inline void timed_effect_set_colors(real red0, real green0, real blue0, real alpha0,
	real red1, real green1, real blue1, real alpha1)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;
	if (globals)
	{
		globals->custom_colors_enabled = true;
		globals->first_color.red = red0;
		globals->first_color.green = green0;
		globals->first_color.blue = blue0;
		globals->first_color.alpha = alpha0;
		globals->second_color.red = red1;
		globals->second_color.green = green1;
		globals->second_color.blue = blue1;
		globals->second_color.alpha = alpha1;
	}
}

/* [715, 716] Set and enable two custom colors or disable their use.
   Each color takes red, green, blue and alpha in that order.
   Disabling them keeps both colors stored. */
// @retail 0x2ab540
void __stdcall hs_effect_set_colors(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_set_colors(
			arguments[0].real_value, arguments[1].real_value, arguments[2].real_value, arguments[3].real_value,
			arguments[4].real_value, arguments[5].real_value, arguments[6].real_value, arguments[7].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_set_colors_signature =
{
	_hs_type_void, 0, hs_effect_set_colors, NULL, 8,
	{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real,
	  _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real }
};

// @retail 0x2ab600
void __stdcall hs_effect_disable_colors(short function_index, long thread_index, bool initialize)
{
	s_timed_effect_globals *globals = g_timed_effect_globals;
	if (globals)
		globals->custom_colors_enabled = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_effect_disable_colors_signature =
{
	_hs_type_void, 0, hs_effect_disable_colors, NULL, 0
};

// [718] Stores two switches. Nothing in the game reads them, so what they were for is unknown.
// @retail 0x2ab670
void __stdcall hs_set_paired_flags(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_hs_paired_flags_second = arguments[1].boolean;
		g_hs_paired_flags_first = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_paired_flags_signature =
{
	_hs_type_void, 0, hs_set_paired_flags, NULL, 2,
	{ _hs_type_boolean, _hs_type_boolean }
};

/* [27, 81, 300, 319, 323, 579, 719, 723, 781] Evaluate arguments for their side effects
   and discard the values. Evaluation stops before the first type mismatch. */
// @retail 0x2ab6c0
void __stdcall hs_evaluate_discard_evaluated_inputs(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_discard_string_signature =
{
	_hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1,
	{ _hs_type_string }
};

/* [726, 727] Set the first local player's vertical look inversion or report the controller setting.
   Without a controller the setter does nothing and the query returns false.
   The setter requests a profile save even if a signed-out slot ignores the change. */
// @retail 0x2ab700
void __stdcall hs_player_invert_look(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		player_profile_set_invert_look(arguments[0].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_invert_look_signature =
{
	_hs_type_void, 0, hs_player_invert_look, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2ab740
void __stdcall hs_player_is_look_inverted(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	result.boolean = player_control_is_look_inverted();
	hs_thread_return_value(thread_index, result.bits);
}

extern s_hs_builtin_signature const g_hs_is_look_inverted_signature =
{
	_hs_type_boolean, 0, hs_player_is_look_inverted, NULL, 0
};

/* [729] Returns the profile's last campaign map ID, even if it is NONE.
   Supply a valid controller slot or NONE. NONE, a signed-out slot or a missing file index gives 1. */
// @retail 0x2ab760
void __stdcall hs_player_selected_level(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, player_slot_get_selected_level(arguments[0].short_integer));
}

extern s_hs_builtin_signature const g_hs_player_selected_level_signature =
{
	_hs_type_long_integer, 0, hs_player_selected_level, NULL, 1,
	{ _hs_type_short_integer }
};

// [750-752] Hide all objectives or reveal or complete those through the given index (0 through 4).
// Reveal preserves completed objectives. Reveal and complete ignore invalid indices.
// @retail 0x2ab7a0
void __stdcall hs_objectives_reset(short function_index, long thread_index, bool initialize)
{
	memset(g_mission_objective_states, 0, k_mission_objective_count * sizeof(long));
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_objectives_reset_signature =
{
	_hs_type_void, 0, hs_objectives_reset, NULL, 0
};

// @retail 0x2ab7d0
void __stdcall hs_objectives_reveal_through(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		mission_objectives_reveal_through(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objectives_reveal_through_signature =
{
	_hs_type_void, 0, hs_objectives_reveal_through, NULL, 1,
	{ _hs_type_long_integer }
};

// @retail 0x2ab810
void __stdcall hs_objectives_complete_through(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long last = arguments[0].long_integer;
		if (PIN(last, 0, k_mission_objective_count - 1) == last)
		{
			for (long i = 0; i <= last; i++)
				g_mission_objective_states[i] = _mission_objective_state_completed;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objectives_complete_through_signature =
{
	_hs_type_void, 0, hs_objectives_complete_through, NULL, 1,
	{ _hs_type_long_integer }
};

/* [753] Sets rumble suppression without affecting controller input. True suppresses rumble. */
// @retail 0x2ab880
void __stdcall hs_disable_controller_rumble(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_input_globals.feedback_suppressed = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_disable_controller_rumble_signature =
{
	_hs_type_void, 0, hs_disable_controller_rumble, NULL, 1,
	{ _hs_type_boolean }
};

/* [779] Tries to play the credits movie even if the file check fails.
   attract_mode_movie_path always returns true. */
// @retail 0x2ab8c0
void __stdcall hs_movie_play_credits(short function_index, long thread_index, bool initialize)
{
	char path[k_movie_path_length];

	path[0] = 0;
	if (attract_mode_movie_path(path, "credits"))
		bink_playback_open_movie(path, k_credits_movie_flags);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_movie_play_credits_signature =
{
	_hs_type_void, 0, hs_movie_play_credits, NULL, 0
};

/* [780] Returns the time left in the movie in ticks at 30 per second, or zero without an open movie. */
// @retail 0x2ab910
void __stdcall hs_movie_ticks_remaining(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, bink_playback_ticks_remaining());
}

extern s_hs_builtin_signature const g_hs_movie_ticks_remaining_signature =
{
	_hs_type_long_integer, 0, hs_movie_ticks_remaining, NULL, 0
};

/* Stops a named interpolator without losing its current value and returns its index or NONE. */
inline long interpolator_stop(long name)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state)
		state->active = false;
	return index;
}

/* [836] Returns a new list of matching descendants. A definition of NONE accepts all.
   A missing parent or no free list gives NONE.
   When references run out, the count still includes matches the list cannot hold. */
// @retail 0x2ab980
void __stdcall hs_object_list_children(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, object_list_from_children(arguments[0].long_integer,
			arguments[1].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_object_list_children_signature =
{
	_hs_type_object_list, 0, hs_object_list_children, NULL, 2,
	{ _hs_type_object, _hs_type_object_definition }
};

/* Sets the named interpolator's value, activates it and returns its index.
   A missing name gives NONE. */
inline long interpolator_set(long name, real value)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state)
	{
		state->value = value;
		state->active = true;
	}
	return index;
}

/* [847, 848] Start a linear or cosine transition to a target over the given seconds.
   Both clear accumulated input and return the interpolator index or NONE for a missing name.
   A nonpositive duration sets the value to zero on the next active update. */
// @retail 0x2ab9c0
void __stdcall hs_interpolator_start(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, interpolator_start(arguments[0].long_integer,
			arguments[1].real_value, arguments[2].real_value));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_start_signature =
{
	_hs_type_long_integer, 0, hs_interpolator_start, NULL, 3,
	{ _hs_type_string_id, _hs_type_real, _hs_type_real }
};

// @retail 0x2aba10
void __stdcall hs_interpolator_start_eased(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, interpolator_start_eased(arguments[0].long_integer,
			arguments[1].real_value, arguments[2].real_value));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_start_eased_signature =
{
	_hs_type_long_integer, 0, hs_interpolator_start_eased, NULL, 3,
	{ _hs_type_string_id, _hs_type_real, _hs_type_real }
};

/* [849, 850] Pause or resume a named interpolator and return its index or NONE if missing.
   Resume shifts both endpoints by the time since the last saved update to preserve progress. */
// @retail 0x2aba60
void __stdcall hs_interpolator_stop(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, interpolator_stop(arguments[0].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_stop_signature =
{
	_hs_type_long_integer, 0, hs_interpolator_stop, NULL, 1,
	{ _hs_type_string_id }
};

// @retail 0x2abac0
void __stdcall hs_interpolator_resume(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, interpolator_resume(arguments[0].long_integer));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_resume_signature =
{
	_hs_type_long_integer, 0, hs_interpolator_resume, NULL, 1,
	{ _hs_type_string_id }
};

/* [851, 852] Select a named interpolator for the next toggle and always return false.
   An unknown name keeps the previous selection. */
// @retail 0x2abb00
void __stdcall hs_interpolator_select_for_toggle(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = interpolator_select_for_toggle(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_select_for_toggle_signature =
{
	_hs_type_boolean, 0, hs_interpolator_select_for_toggle, NULL, 1,
	{ _hs_type_string_id }
};
extern s_hs_builtin_signature const g_hs_interpolator_select_for_toggle_alias =
{
	_hs_type_boolean, 0, hs_interpolator_select_for_toggle, NULL, 1,
	{ _hs_type_string_id }
};

/* [853] Activates the interpolator, sets its value and returns its index or NONE if missing.
   The next active update uses the existing ramp, or zero for a nonpositive duration. */
// @retail 0x2abb50
void __stdcall hs_interpolator_set_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long interpolator_name = arguments[0].long_integer;
		hs_thread_return_value(thread_index, interpolator_set(interpolator_name, arguments[1].real_value));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_set_value_signature =
{
	_hs_type_long_integer, 0, hs_interpolator_set_value, NULL, 2,
	{ _hs_type_string_id, _hs_type_real }
};

/* [854-856] Read the current, starting or target value of a named interpolator.
   Passing true applies the interpolator's function. A missing name gives zero. */
// @retail 0x2abbc0
void __stdcall hs_interpolator_current_value(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.real_value = interpolator_current_value(arguments[0].long_integer, arguments[1].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_current_value_signature =
{
	_hs_type_real, 0, hs_interpolator_current_value, NULL, 2,
	{ _hs_type_string_id, _hs_type_boolean }
};

inline real interpolator_get_start_value(long name, bool apply_function)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real value = 0.0f;
	if (state)
	{
		value = state->start_value;
		if (apply_function)
			value = interpolator_evaluate(index, value);
	}
	return value;
}

// @retail 0x2abc10
void __stdcall hs_interpolator_start_value(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long interpolator_name = arguments[0].long_integer;
		result.real_value = interpolator_get_start_value(interpolator_name, arguments[1].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_start_value_signature =
{
	_hs_type_real, 0, hs_interpolator_start_value, NULL, 2,
	{ _hs_type_string_id, _hs_type_boolean }
};

inline real interpolator_get_target_value(long name, bool apply_function)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real value = 0.0f;
	if (state)
	{
		value = state->target_value;
		if (apply_function)
			value = interpolator_evaluate(index, value);
	}
	return value;
}

// @retail 0x2abca0
void __stdcall hs_interpolator_target_value(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long interpolator_name = arguments[0].long_integer;
		result.real_value = interpolator_get_target_value(interpolator_name, arguments[1].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_target_value_signature =
{
	_hs_type_real, 0, hs_interpolator_target_value, NULL, 2,
	{ _hs_type_string_id, _hs_type_boolean }
};

/* [857, 858] Return accumulated input or progress, or zero for a missing name.
   Input sums raw source values times frame seconds. The source must have no input or scale.
   Progress is the elapsed fraction, at least zero, or zero for a nonpositive duration.
   Linear progress can exceed 1. Cosine easing stops at 1. */
// @retail 0x2abd30
void __stdcall hs_interpolator_accumulated_input(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, interpolator_accumulated_input(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_interpolator_accumulated_input_signature =
{
	_hs_type_real, 0, hs_interpolator_accumulated_input, NULL, 1,
	{ _hs_type_string_id }
};

// @retail 0x2abd80
void __stdcall hs_interpolator_progress(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.real_value = interpolator_progress(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_progress_signature =
{
	_hs_type_real, 0, hs_interpolator_progress, NULL, 1,
	{ _hs_type_string_id }
};

/* [859, 860] Give the script the named interpolator's start or end time in seconds of game time.
   A missing interpolator gives zero. */
// @retail 0x2abdd0
void __stdcall hs_interpolator_start_time(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, interpolator_start_time(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_interpolator_start_time_signature =
{
	_hs_type_real, 0, hs_interpolator_start_time, NULL, 1,
	{ _hs_type_string_id }
};

// @retail 0x2abe20
void __stdcall hs_interpolator_end_time(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, interpolator_get_end_time(arguments[0].long_integer));
}

extern s_hs_builtin_signature const g_hs_interpolator_end_time_signature =
{
	_hs_type_real, 0, hs_interpolator_end_time, NULL, 1,
	{ _hs_type_string_id }
};

inline real interpolator_convert_value(long name, real value_in, bool apply_function)
{
	long index = NONE;
	real value = 0.0f;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state)
	{
		value = value_in;
		if (apply_function)
			value = interpolator_evaluate(index, value);
	}
	return value;
}

/* [861] Applies the interpolator's function to the supplied value only if the last argument is true.
   A missing name gives zero either way. */
// @retail 0x2abe70
void __stdcall hs_interpolator_convert_value(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long interpolator_name = arguments[0].long_integer;
		result.real_value = interpolator_convert_value(interpolator_name, arguments[1].real_value, arguments[2].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_convert_value_signature =
{
	_hs_type_real, 0, hs_interpolator_convert_value, NULL, 3,
	{ _hs_type_string_id, _hs_type_real, _hs_type_boolean }
};

/* [862-864] Sample a ramp at a fraction of its duration, an absolute game time or a delay from
   its current time. Times are in seconds. A true final argument applies the function to the sample.
   A missing name gives zero, as does a nonpositive duration for either time query. */
// @retail 0x2abf00
void __stdcall hs_interpolator_at_fraction(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.real_value = interpolator_value_at_fraction(arguments[0].long_integer, arguments[1].real_value,
			arguments[2].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_at_fraction_signature =
{
	_hs_type_real, 0, hs_interpolator_at_fraction, NULL, 3,
	{ _hs_type_string_id, _hs_type_real, _hs_type_boolean }
};

// @retail 0x2abf60
void __stdcall hs_interpolator_at_time(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.real_value = interpolator_value_at_time(arguments[0].long_integer, arguments[1].real_value,
			arguments[2].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_at_time_signature =
{
	_hs_type_real, 0, hs_interpolator_at_time, NULL, 3,
	{ _hs_type_string_id, _hs_type_real, _hs_type_boolean }
};

// @retail 0x2abfc0
void __stdcall hs_interpolator_after_delay(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.real_value = interpolator_value_after(arguments[0].long_integer, arguments[1].real_value,
			arguments[2].boolean);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_after_delay_signature =
{
	_hs_type_real, 0, hs_interpolator_after_delay, NULL, 3,
	{ _hs_type_string_id, _hs_type_real, _hs_type_boolean }
};

/* [865, 866] Pause or resume all interpolators.
   Resuming shifts the times of only the ones that were stopped. */
// @retail 0x2ac020
void __stdcall hs_interpolators_stop_all(short function_index, long thread_index, bool initialize)
{
	interpolators_stop_all();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_interpolators_stop_all_signature =
{
	_hs_type_void, 0, hs_interpolators_stop_all, NULL, 0
};

// @retail 0x2ac040
void __stdcall hs_interpolators_resume_all(short function_index, long thread_index, bool initialize)
{
	interpolators_resume_all();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_interpolators_resume_all_signature =
{
	_hs_type_void, 0, hs_interpolators_resume_all, NULL, 0
};

/* [867] Moves the interpolator selected by the last successful lookup to 1 if its value
   is below 0.5, or to 0 otherwise. The change takes two seconds. */
// @retail 0x2ac060
void __stdcall hs_interpolator_toggle_last(short function_index, long thread_index, bool initialize)
{
	interpolators_toggle_last_used();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_interpolator_toggle_last_signature =
{
	_hs_type_void, 0, hs_interpolator_toggle_last, NULL, 0
};

/* [869-871] Fade stopped weather in, fade running weather out or change the target strength.
   Fade times are in seconds, with a minimum of 0.0001.
   The strength command takes duration first, then strength (0 to 1), which it saves even when off. */
// @retail 0x2ac080
void __stdcall hs_weather_fade_in(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weather_start_fade_in(arguments[0].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weather_fade_in_signature =
{
	_hs_type_void, 0, hs_weather_fade_in, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ac0c0
void __stdcall hs_weather_fade_out(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weather_start_fade_out(arguments[0].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weather_fade_out_signature =
{
	_hs_type_void, 0, hs_weather_fade_out, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ac100
void __stdcall hs_weather_set_strength(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weather_set_fade_target(arguments[0].real_value, arguments[1].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weather_set_strength_signature =
{
	_hs_type_void, 0, hs_weather_set_strength, NULL, 2,
	{ _hs_type_real, _hs_type_real }
};

/* [873] Tries to attach a new weapon at the supplied object and weapon markers.
   Candidates come from the first living local unit, then the first starting profile,
   then the object's own weapons if it is a biped. Each fallback requires an empty list.
   The first candidate with the best animation weapon class wins. */
// @retail 0x2ac150
void __stdcall hs_object_attach_player_weapon(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_attach_player_weapon(arguments[0].long_integer, arguments[1].long_integer, arguments[2].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_attach_player_weapon_signature =
{
	_hs_type_void, 0, hs_object_attach_player_weapon, NULL, 3,
	{ _hs_type_object, _hs_type_string_id, _hs_type_string_id }
};

/* [874] Moves children from the first marker's node to the second marker on the same parent,
   using the third marker on each child. A missing named source prevents the move.
   An empty source name can select node zero. Other missing markers use the first node. */
// @retail 0x2ac1a0
void __stdcall hs_object_reattach_children(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_children_reattach(arguments[0].long_integer, arguments[1].long_integer, arguments[2].long_integer,
			arguments[3].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_reattach_children_signature =
{
	_hs_type_void, 0, hs_object_reattach_children, NULL, 4,
	{ _hs_type_object, _hs_type_string_id, _hs_type_string_id, _hs_type_string_id }
};

/* [875] Controls ground spray from skating vehicles while driver power is positive. */
// @retail 0x2ac1f0
void __stdcall hs_vehicle_enable_spray(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_vehicle_ground_spray_enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_enable_spray_signature =
{
	_hs_type_void, 0, hs_vehicle_enable_spray, NULL, 1,
	{ _hs_type_boolean }
};

/* [876, 877] Enable and announce a campaign modifier once or check whether it is active.
   Enabling clears all local message queues and sends any text to the first local user with a player.
   The query returns false outside the campaign or for an invalid index. */
// @retail 0x2ac230
void __stdcall hs_campaign_modifier_enable(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		// The first request turns the modifier on even if its message cannot be shown.
		campaign_modifier_enable(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_campaign_modifier_enable_signature =
{
	_hs_type_void, 0, hs_campaign_modifier_enable, NULL, 1,
	{ _hs_type_long_integer }
};

// @retail 0x2ac270
void __stdcall hs_campaign_modifier_is_active(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		result.boolean = campaign_modifier_is_active(arguments[0].long_integer);
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_campaign_modifier_is_active_signature =
{
	_hs_type_boolean, 0, hs_campaign_modifier_is_active, NULL, 1,
	{ _hs_type_long_integer }
};

inline void looping_sound_set_volumes(real direct_gain, real direct_hf_gain, real reverb_gain,
	real unused_fourth_gain, long filter_frequency, real filter_gain)
{
	s_looping_sound_globals *globals = g_object_looping_sound_globals;

	globals->gains[0] = direct_gain;
	globals->gains[1] = direct_hf_gain;
	globals->gains[2] = reverb_gain;
	globals->gains[3] = unused_fourth_gain;
	globals->filter_frequency = filter_frequency;
	globals->filter_gain = filter_gain;
	sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
}

/* [878] Sets direct, high-frequency direct and reverb gains. The fourth gain is stored but unused.
   The driver limits all four to 0 through 1. The last two arguments set the filter cutoff in hertz
   and gain in decibels. */
// @retail 0x2ac2f0
void __stdcall hs_sound_set_global_volumes(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_set_volumes(arguments[0].real_value, arguments[1].real_value, arguments[2].real_value,
			arguments[3].real_value, arguments[4].long_integer, arguments[5].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_set_volumes_signature =
{
	_hs_type_void, 0, hs_sound_set_global_volumes, NULL, 6,
	{ _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real,
	  _hs_type_long_integer, _hs_type_real }
};

/* [879] Reloads the sound processor's effects image. If both voice systems are initialized,
   it stops the voice engine first. Every download attempt calls voice_start_engine afterward. */
// @retail 0x2ac380
void __stdcall hs_sound_reload_effects(short function_index, long thread_index, bool initialize)
{
	sound_effects_reload_image();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_sound_reload_effects_signature =
{
	_hs_type_void, 0, hs_sound_reload_effects, NULL, 0
};

// [880] Requests a checkpoint without safety checks, even during a cutscene.
// Outside cutscenes it first restores body vitality and clears body stun for injured players.
// A map change or revert can cancel the save.
// @retail 0x2ac3a0
void __stdcall hs_checkpoint_request_during_cutscene(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(_checkpoint_stage_cutscene);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_checkpoint_request_signature =
{
	_hs_type_void, 0, hs_checkpoint_request_during_cutscene, NULL, 0
};

/* [881] Blocks player reverts while the next campaign map is pending.
   The check passes if there is no next map, the map is cached or three copy attempts fail.
   Ending the cutscene leaves the check in effect. */
// @retail 0x2ac3e0
void __stdcall hs_cutscene_require_revert_check(short function_index, long thread_index, bool initialize)
{
	g_cutscene_globals->requires_revert_check = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_revert_check_signature =
{
	_hs_type_void, 0, hs_cutscene_require_revert_check, NULL, 0
};

/* [882] Controls the primary background loop's occasional sounds during cutscenes. */
// @retail 0x2ac400
void __stdcall hs_sound_allow_cutscene_loop_details(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_object_looping_sound_globals->allows_cutscene_loop_details = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_cutscene_loop_details_signature =
{
	_hs_type_void, 0, hs_sound_allow_cutscene_loop_details, NULL, 1,
	{ _hs_type_boolean }
};

/* [883] Sets the screen gamma. It clamps the supplied value to the range 0 to 5. */
// @retail 0x2ac450
void __stdcall hs_screen_set_gamma(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real gamma = arguments[0].real_value;
		gamma = PIN(gamma, 0.0f, k_maximum_screen_gamma);
		g_timed_effect_globals->screen_gamma = gamma;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_screen_set_gamma_signature =
{
	_hs_type_void, 0, hs_screen_set_gamma, NULL, 1,
	{ _hs_type_real }
};

/* [884] Requests geometry for one render model section or all sections if the index is NONE.
   A model of NONE does nothing. A change of model also requests its shader bitmaps
   and first light transfer block, even for an invalid section index. */
// @retail 0x2ac4b0
void __stdcall hs_model_request_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		render_model_request_resources(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_model_request_resources_signature =
{
	_hs_type_void, 0, hs_model_request_resources, NULL, 2,
	{ _hs_type_render_model, _hs_type_long_integer }
};

/* [885] Requests resources for a section of the loaded structure called a cluster, excluding
   instance geometry. With the flag set, the index selects an instance definition's geometry instead.
   [886] Requests a cluster's baked vertex colors from the lightmap.
   Both apply only to the loaded structure and ignore invalid indices. */
// @retail 0x2ac500
void __stdcall hs_structure_request_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		structure_bsp_request_resources(arguments[0].short_integer, arguments[1].long_integer, arguments[2].boolean);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_structure_request_resources_signature =
{
	_hs_type_void, 0, hs_structure_request_resources, NULL, 3,
	{ _hs_type_structure_bsp, _hs_type_long_integer, _hs_type_boolean }
};

// @retail 0x2ac550
void __stdcall hs_lightmap_request_vertex_colors(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		lightmap_request_vertex_colors(arguments[0].short_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_lightmap_vertex_colors_signature =
{
	_hs_type_void, 0, hs_lightmap_request_vertex_colors, NULL, 2,
	{ _hs_type_structure_bsp, _hs_type_long_integer }
};

/* [887] Requests one image from a bitmap tag. A tag of NONE does nothing.
   Otherwise, the caller must supply a valid image index. */
// @retail 0x2ac5a0
void __stdcall hs_bitmap_request_image(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long bitmap_tag_index = arguments[0].long_integer;
		if (bitmap_tag_index != NONE)
		{
			s_bitmap_tag *group = g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
			// The texture cache uses its own view of one image.
			texture_cache_bitmap_request((s_bitmap_data *)&group->bitmaps[arguments[1].long_integer]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bitmap_request_image_signature =
{
	_hs_type_void, 0, hs_bitmap_request_image, NULL, 2,
	{ _hs_type_bitmap, _hs_type_long_integer }
};

// [888] Returns 55 in every game mode and on every map.
// @retail 0x2ac600
void __stdcall hs_return_constant_55(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, 55);
}

extern s_hs_builtin_signature const g_hs_constant_55_signature =
{
	_hs_type_long_integer, 0, hs_return_constant_55, NULL, 0
};

/* [889] Enables or disables overrides for cutscene bloom, the glow around bright areas.
   [890] Requests a reset with true or cancels it with false.
   The next cutscene bloom pass clears and disables the overrides if a reset is pending. */
// @retail 0x2ac620
void __stdcall hs_bloom_enable_overrides(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->is_enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_enable_overrides_signature =
{
	_hs_type_void, 0, hs_bloom_enable_overrides, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2ac660
void __stdcall hs_bloom_request_reset(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->reset_requested = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_request_reset_signature =
{
	_hs_type_void, 0, hs_bloom_request_reset, NULL, 1,
	{ _hs_type_boolean }
};

/* [891-895] Override bloom pass count, brightness threshold, strength, falloff or bright-sample weight.
   Falloff controls the increase in sample spacing per pass. A value of -1 removes an override.
   The pass count has a minimum of zero. Other settings range from 0 to 1. */
// @retail 0x2ac6b0
void __stdcall hs_bloom_set_passes(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->blur_pass_count = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_passes_signature =
{
	_hs_type_void, 0, hs_bloom_set_passes, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ac700
void __stdcall hs_bloom_set_brightness_threshold(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->brightness_threshold = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_brightness_threshold_signature =
{
	_hs_type_void, 0, hs_bloom_set_brightness_threshold, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ac750
void __stdcall hs_bloom_set_strength(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->strength = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_strength_signature =
{
	_hs_type_void, 0, hs_bloom_set_strength, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ac7a0
void __stdcall hs_bloom_set_falloff(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->falloff = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_falloff_signature =
{
	_hs_type_void, 0, hs_bloom_set_falloff, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ac7f0
void __stdcall hs_bloom_set_brightness_weight(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->brightness_weight = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_brightness_weight_signature =
{
	_hs_type_void, 0, hs_bloom_set_brightness_weight, NULL, 1,
	{ _hs_type_real }
};

/* [896] Controls whether bright colors reduce the glow.
   [897] Chooses whether the glow replaces the picture or adds to it. */
// @retail 0x2ac840
void __stdcall hs_bloom_set_blending(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->source_blending_enabled = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_blending_signature =
{
	_hs_type_void, 0, hs_bloom_set_blending, NULL, 1,
	{ _hs_type_boolean }
};

// @retail 0x2ac890
void __stdcall hs_bloom_set_discard_destination(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->discards_destination = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_discard_destination_signature =
{
	_hs_type_void, 0, hs_bloom_set_discard_destination, NULL, 1,
	{ _hs_type_boolean }
};

// [898] Sets a bloom override flag that the bloom pass never reads. A bloom reset clears it.
// @retail 0x2ac8e0
void __stdcall hs_bloom_set_unused_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->unused_script_flag = arguments[0].boolean;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_unused_flag_signature =
{
	_hs_type_void, 0, hs_bloom_set_unused_flag, NULL, 1,
	{ _hs_type_boolean }
};

/* [899, 900] Override the final glow mask scale or the gain per blur pass.
   Each pass multiplies the average mask by 1 plus the gain. Defaults are 1 and 0.4 respectively.
   A value of -1 keeps the default. Other values are limited to 0 through 1. */
// @retail 0x2ac930
void __stdcall hs_bloom_set_alpha(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->composite_alpha = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_alpha_signature =
{
	_hs_type_void, 0, hs_bloom_set_alpha, NULL, 1,
	{ _hs_type_real }
};

// @retail 0x2ac980
void __stdcall hs_bloom_set_alpha_boost(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->blur_alpha_boost = arguments[0].real_value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_alpha_boost_signature =
{
	_hs_type_void, 0, hs_bloom_set_alpha_boost, NULL, 1,
	{ _hs_type_real }
};

/* [901] Requests priority loading of geometry and textures and returns immediately.
   Both caches count down three frames and wait for eligible loads on the last frame.
   Multiplayer ignores the request. */
// @retail 0x2ac9d0
void __stdcall hs_resources_request_wait(short function_index, long thread_index, bool initialize)
{
	g_resource_loading_full_wait_requested = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_resources_request_wait_signature =
{
	_hs_type_void, 0, hs_resources_request_wait, NULL, 0
};

/* [902] Suppresses the environment refresh for sounds kept across a revert. The load then clears the flag. */
// @retail 0x2ac9f0
void __stdcall hs_sound_skip_environment_refresh(short function_index, long thread_index, bool initialize)
{
	g_object_looping_sound_globals->skip_environment_refresh = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_sound_skip_refresh_signature =
{
	_hs_type_void, 0, hs_sound_skip_environment_refresh, NULL, 0
};

/* [906, 907] These switches control object shadows during cutscenes.
   Outside a cutscene the shadow test always passes. */
// @retail 0x2aca10
void __stdcall hs_cutscene_disable_object_shadows(short function_index, long thread_index, bool initialize)
{
	g_cutscene_object_shadows_enabled = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_disable_shadows_signature =
{
	_hs_type_void, 0, hs_cutscene_disable_object_shadows, NULL, 0
};

// @retail 0x2aca30
void __stdcall hs_cutscene_enable_object_shadows(short function_index, long thread_index, bool initialize)
{
	g_cutscene_object_shadows_enabled = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_enable_shadows_signature =
{
	_hs_type_void, 0, hs_cutscene_enable_object_shadows, NULL, 0
};

/* [45] Applies a scripted hit to local players' units only. Distributed clients skip it. */
// @retail 0x2a12b0
void __stdcall hs_players_damage_local(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_local_player_units(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_local_player_damage_signature =
{
	_hs_type_void, 0, hs_players_damage_local, NULL, 1,
	{ _hs_type_damage }
};

/* [242] Reports true if the unit carries a weapon of the given definition.
   The search covers all four weapon slots, including weapons held in reserve. */
// @retail 0x2a4380
void __stdcall hs_unit_has_weapon_in_inventory(short function_index, long thread_index, bool initialize)
{
	script_value result = { 0 };
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[1].long_integer;
		long unit_index = arguments[0].long_integer;
		bool has_weapon = false;
		if (unit_index != NONE && definition_index != NONE)
			has_weapon = unit_has_weapon_definition(unit_index, definition_index);
		result.boolean = has_weapon;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_unit_has_weapon_signature =
{
	_hs_type_boolean, 0, hs_unit_has_weapon_in_inventory, NULL, 2,
	{ _hs_type_unit, _hs_type_object_definition }
};

/* [508, 509] Request a change of structure by numeric index or structure reference.
   Selecting the current structure cancels a pending switch. */
// @retail 0x2a9580
void __stdcall hs_structure_request_switch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		main_ask_to_change_bsp(arguments[0].short_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bsp_switch_index_signature =
{
	_hs_type_void, 0, hs_structure_request_switch, NULL, 1,
	{ _hs_type_short_integer }
};
extern s_hs_builtin_signature const g_hs_bsp_switch_reference_signature =
{
	_hs_type_void, 0, hs_structure_request_switch, NULL, 1,
	{ _hs_type_structure_bsp }
};

/* [605] Requests the first chunk of each track's normal loop sound, using the first
   variation in the first pitch range. A looping sound of NONE does nothing. */
// @retail 0x2aa0b0
void __stdcall hs_looping_sound_preload(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_definition_request_first_chunks(arguments[0].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_preload_signature =
{
	_hs_type_void, 0, hs_looping_sound_preload, NULL, 1,
	{ _hs_type_looping_sound }
};

/* [717] Changes one of 32 timed values toward a target over the given seconds.
   Zero seconds sets both endpoints to the target. A negative duration holds the starting value.
   timed_effect_get_value limits the result to 0 through 1. Only the next change of a value
   calls it, so what the values control is unknown. */
// @retail 0x2ab620
void __stdcall hs_effect_animate_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_value_start(arguments[0].long_integer, arguments[1].real_value, arguments[2].real_value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_animate_value_signature =
{
	_hs_type_void, 0, hs_effect_animate_value, NULL, 3,
	{ _hs_type_long_integer, _hs_type_real, _hs_type_real }
};

/* [782] Sets how much room a sound output channel, or mix bin, leaves for louder sounds before clipping.
   This allowance is called headroom. Valid bins run from 0 through 31. Headroom is limited to 0 through 7. */
// @retail 0x2ab930
void __stdcall hs_sound_set_mixbin_headroom(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_driver_set_mixbin_headroom(arguments[0].long_integer, arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_mixbin_headroom_signature =
{
	_hs_type_void, 0, hs_sound_set_mixbin_headroom, NULL, 2,
	{ _hs_type_long_integer, _hs_type_long_integer }
};

/* [908] Requests the data of a named animation from the cache and discards the search result.
   The search covers the graph, then its inherited graphs. An active cache requests the match
   and all variants after the root, which is the first variant.
   A match after the root requests that variant twice and skips the root. */
// @retail 0x2aca50
void __stdcall hs_animation_lookup(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long graph_index = arguments[0].long_integer;
		if (graph_index != NONE)
			((s_graph_tag *)g_tag_instances[graph_index & k_tag_index_mask].bytes)->animation_by_name(
				arguments[1].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_animation_lookup_signature =
{
	_hs_type_void, 0, hs_animation_lookup, NULL, 2,
	{ _hs_type_animation_graph, _hs_type_string_id }
};

/* [596] Tries to play the sound the requested number of times on the object,
   or without a position if the object is NONE. The count must be nonnegative. */
// @retail 0x2a9db0
void __stdcall hs_sound_play_multiple(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index,
		definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_play_multiple(arguments[0].long_integer, arguments[1].long_integer, arguments[2].real_value,
			arguments[3].long_integer);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_play_multiple_signature =
{
	_hs_type_void, 0, hs_sound_play_multiple, NULL, 4,
	{ _hs_type_sound, _hs_type_object, _hs_type_real, _hs_type_long_integer }
};
