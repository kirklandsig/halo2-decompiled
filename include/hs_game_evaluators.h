/* HS_GAME_EVALUATORS.H: what the script functions' evaluators share */

#ifndef HS_GAME_EVALUATORS_H
#define HS_GAME_EVALUATORS_H

#include "base_definitions.h"
#include "hs.h"

/* script_return_store: stores a script function's value in the calling frame */
void hs_thread_return_value(long thread_index, long value);

/* evaluates a script function's arguments one per call; returns the
   arguments once they are all evaluated, NULL until then */
long *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count, short const *parameter_types, bool initialize);

/* a constant 0 of code not decompiled yet, defined beside the stubs */
extern long const g_sound_source_default_gain;

/* callees not decompiled yet (stubs in src/stubs/lane_a.cpp) */
void __stdcall hs_objects_delete_by_type(long index);
void game_engine_remove_abandoned_objects(void);
long game_engine_get_objective_list(void);
void command_script_stop_animation(void);
void cutscene_begin(void);
void cutscene_end(void);
void game_finish(void);
bool checkpoint_can_save(void);
void hud_messages_clear_all(void);
bool player_control_is_look_inverted(void);
void scenario_ramps_stop_all(void);
void scenario_ramps_resume_all(void);
void sound_effects_reload_image(void);
void players_teleport_outside_volume(short trigger_volume_index, short cutscene_flag_index);
long trigger_volume_list_objects(long trigger_volume_index, long type_mask);
void __stdcall object_recreate_by_name(short name_index);
void __stdcall object_scale_with_children(long object_index, real value, short ticks);
short __stdcall damage_count_missing_markers(long object_index, long name);
void __stdcall scripted_lighting_set_primary_light(real a, real b, real c, real d, real e);
void __stdcall scripted_lighting_set_secondary_light(real a, real b, real c, real d, real e);
void __stdcall hs_object_apply_cutscene_flag(long object_index, short cutscene_flag_index, bool a, bool b);
long __stdcall object_create_by_scenario_name(short name_index, bool flag);
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool flag);
bool __stdcall object_request_resources(long object_index, bool value);
void __stdcall object_set_permutation_by_name(long object_index, long a, long b);
bool __stdcall device_group_request_value(long device_group_index, real value);
bool __stdcall device_change_position_animation(long device_index, long name, real value);
void __stdcall actor_release_and_unlink(long index, bool value);
void __stdcall ai_erase_selection(long ai_index);
void __stdcall ai_reveal_target_actors(long ai_index, long other_ai_index);
long __stdcall ai_build_object_list(long ai_index);
short __stdcall ai_board_squad_vehicles(long ai_index);
long flock_find_by_name(long name);
void command_script_transfer_to_actor(long ai_index, short mode);
void command_script_aim_at_player(bool enable);
void command_script_wait_seconds(real seconds);
void __stdcall command_script_play_animation(long animation_graph_index, long name, real value, bool flag);
void __stdcall command_script_set_vehicle_speed(real value);
void __stdcall camera_scripting_set_field_of_view(real value, short count);
void __stdcall cutscene_title_show(short title_index, real value);
void __stdcall sound_impulse_slot_play_permutation(long sound_index, long object_index, real scale, long a, long b, long name, long flags);
void __stdcall looping_sound_start_by_tag(long looping_sound_index, long object_index, real scale);
void __stdcall new_hud_fade_start(real a, real b);
bool players_any_flashlight_is_on(void);
bool players_any_is_fully_camouflaged(void);
bool checkpoint_is_combat_clear(void);
void player_hint_request_toggle_button(void);
void player_hint_request_crouch(void);
void player_hint_prioritize_toggle_button(void);
bool __stdcall projectile_find_first(long *value);
void __stdcall hud_set_team_waypoint(short navpoint_index, short team_index, short is_object, long target, real value);
void __stdcall hud_remove_team_waypoint(short team_index, short is_object, long target);
void __stdcall player_profile_set_invert_look(bool value);
void scenario_ramps_toggle_last_used(void);
void __stdcall object_attach_player_weapon(long object_index, long a, long b);
bool __stdcall object_is_tied_to_player(long object_index);

/* defined in other files: movie_player.cpp, and a stub in src/stubs/simulation_object_entities.cpp */
long bink_playback_ticks_remaining(void);
void __stdcall object_request_deletion(long object_index);

#endif
