/* Script evaluators use these functions to collect arguments from a thread's stack,
   call game code and return a result to the calling script. */

#ifndef HS_GAME_EVALUATORS_H
#define HS_GAME_EVALUATORS_H

#include "base_definitions.h"
#include "hs.h"

/* The thread converts the result to the type the caller expects, stores it in the caller's frame
   and pops the current frame. */
void hs_thread_return_value(long thread_index, long value);

/* Set initialize on the first call only. If the next argument matches the expected type, the call
   evaluates that argument and returns NULL. Once the count is reached or a type differs, the call
   returns the frame's argument array. */
long *__stdcall hs_evaluate_frame_collect_parameters(long thread_index, short parameter_count, short const *parameter_types, bool initialize);

/* Omitted sound gains default to zero decibels. */
extern long const g_sound_source_default_gain;

/* The index is a type mask. Both zero and NONE select all types. If the vehicle bit (0x2) is set,
   the game first asks each player unit with a parent to exit. Deletion skips child objects and
   objects tied to players. */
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

/* The search checks up to 128 nearby objects of the requested types and returns a new script
   list containing those whose centers lie inside the volume. */
long trigger_volume_list_objects(long trigger_volume_index, long type_mask);
void __stdcall object_recreate_by_name(short name_index);
void __stdcall object_scale_with_children(long object_index, real value, short ticks);
short __stdcall damage_count_missing_markers(long object_index, long name);

/* Both lights take pitch and yaw in degrees followed by three color components.
   The game stores the reverse of the direction given by the angles. */
void __stdcall scripted_lighting_set_primary_light(real a, real b, real c, real d, real e);
void __stdcall scripted_lighting_set_secondary_light(real a, real b, real c, real d, real e);

/* The first switch applies the flag's position. The second applies its facing and turns
   the local player's view when the object is the player's unit. */
void __stdcall hs_object_apply_cutscene_flag(long object_index, short cutscene_flag_index, bool a, bool b);

/* If the name is in use, creation returns NONE unless the flag is set. Setting the flag frees
   the name for a new object and leaves the old object in the game. */
long __stdcall object_create_by_scenario_name(short name_index, bool flag);

/* A region index of NONE selects every region. The flag allows a return to a lower damage state. */
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool flag);

/* The request covers the object and its children and skips bitmaps when value is true.
   Otherwise the readiness check includes lightmaps but does not wait for ordinary textures. */
bool __stdcall object_request_resources(long object_index, bool value);

/* The names select the region and permutation, in that order. A zero region name selects all
   regions. A zero permutation name clears the selection in each affected region. */
void __stdcall object_set_permutation_by_name(long object_index, long a, long b);
bool __stdcall device_group_request_value(long device_group_index, real value);

/* The value gives the blend time in seconds. If the named animation fails to start, the device
   tries the default animation and the call returns false. */
bool __stdcall device_change_position_animation(long device_index, long name, real value);

/* The actor's unit stays in the game. A true value preserves the squad's member
   count and records a casualty if the assault tracks this actor. */
void __stdcall actor_release_and_unlink(long index, bool value);
void __stdcall ai_erase_selection(long ai_index);
void __stdcall ai_reveal_target_actors(long ai_index, long other_ai_index);
long __stdcall ai_build_object_list(long ai_index);
short __stdcall ai_board_squad_vehicles(long ai_index);
long flock_find_by_name(long name);

/* The first selected actor takes over the current script. Mode 0 replaces the actor's queue,
   mode 1 puts the script at the front and mode 2 adds it at the end. */
void command_script_transfer_to_actor(long ai_index, short mode);
void command_script_aim_at_player(bool enable);
void command_script_wait_seconds(real seconds);

/* The value scales how long the script waits for the animation. The flag enables blending
   from the unit's current pose. If the animation fails to start, the script continues at once. */
void __stdcall command_script_play_animation(long animation_graph_index, long name, real value, bool flag);
void __stdcall command_script_set_vehicle_speed(real value);

/* The angle is in degrees. Each tick of the transition lasts 1/30 of a second.
   An out-of-range angle restores the default field of view. */
void __stdcall camera_scripting_set_field_of_view(real value, short count);

/* The value gives the delay in seconds. The game drops the title if all four slots are full. */
void __stdcall cutscene_title_show(short title_index, real value);

/* Playback clamps scale to the range 0 to 1 and ignores the two gain arguments.
   Pass zero for flags or supply the address of a real to receive the duration in seconds.
   If playback fails, the duration is zero. */
void __stdcall sound_impulse_slot_play_permutation(long sound_index, long object_index, real scale, long a, long b, long name, long flags);
void __stdcall looping_sound_start_by_tag(long looping_sound_index, long object_index, real scale);

/* The first argument sets the target opacity for the whole HUD. The second gives the fade time
   in seconds. Zero seconds changes the opacity immediately. */
void __stdcall new_hud_fade_start(real a, real b);
bool players_any_flashlight_is_on(void);
bool players_any_is_fully_camouflaged(void);
bool checkpoint_is_combat_clear(void);
void player_hint_request_toggle_button(void);
void player_hint_request_crouch(void);
void player_hint_prioritize_toggle_button(void);

/* On success, value receives the first projectile's object index. On failure it stays unchanged. */
bool __stdcall projectile_find_first(long *value);

/* Both commands target a cutscene flag when is_object is 0 and an object when it is 1.
   The value offsets the waypoint vertically in world units. Each local player has four slots. */
void __stdcall hud_set_team_waypoint(short navpoint_index, short team_index, short is_object, long target, real value);
void __stdcall hud_remove_team_waypoint(short team_index, short is_object, long target);
void __stdcall player_profile_set_invert_look(bool value);
void scenario_ramps_toggle_last_used(void);

/* The game creates a new weapon for the cutscene. The two marker names identify the attachment
   points on the object and the new weapon, in that order. */
void __stdcall object_attach_player_weapon(long object_index, long a, long b);
bool __stdcall object_is_tied_to_player(long object_index);

long bink_playback_ticks_remaining(void);
void __stdcall object_request_deletion(long object_index);

#endif
