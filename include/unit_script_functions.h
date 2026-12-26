/* What scripts can ask of units and make them do: health, seats, scripted animations and single flags. The
   script evaluators in hs_game_evaluators.cpp call these functions. */

#ifndef UNIT_SCRIPT_FUNCTIONS_H
#define UNIT_SCRIPT_FUNCTIONS_H

#include "base_definitions.h"

void object_list_set_health_limits(long list_index, real maximum_body_vitality, real maximum_shield_vitality);
bool unit_is_holding_weapon_type(long unit_index, long definition_index);
void unit_list_set_hit_reactions_disabled(long list_index, bool disabled);
void unit_list_set_delete_dropped_items(long list_index);
void unit_set_motion_stopped(long unit_index, bool stopped);
void unit_set_alive_value_exported(long unit_index, bool exported);
void unit_set_camouflage_over_time(long unit_index, bool enabled, real seconds);
void unit_open(long unit_index);
void unit_close(long unit_index);
bool unit_is_spawning_squad(long unit_index);
void unit_aim_raise_weapon(long unit_index, short ticks);
void unit_aim_lower_weapon(long unit_index, short ticks);
bool unit_is_in_vehicle_seat(long vehicle_index, long label, long unit_index);
bool vehicle_seat_has_unit_from_list(long vehicle_index, long label, long list_index);
void unit_enter_seat_with_label(long unit_index, long vehicle_index, long label);
void unit_board_seat_of_current_vehicle(long unit_index, long label);
void unit_leave_seat_by_mode(long unit_index, short mode);
short vehicle_load_units_from_list(long vehicle_index, long filter_range, long list_index);
short vehicle_unload_riders(long vehicle_index, long filter_range);
void local_player_force_melee(void);
void biped_set_stationary_turn_disabled(long unit_index, bool disabled);
void vehicle_set_player_entry_allowed(long unit_index, bool allowed);
void unit_set_only_hurt_by_player_team(long unit_index, bool only_player_team);
bool unit_start_scripted_animation(long unit_index, long animation_graph_index, long animation_name, bool interpolate,
	long attached_object_index, bool loop);
void unit_end_scripted_animation(long unit_index, long mode_name);
real unit_scripted_animation_get_time_left(long unit_index);
bool unit_is_playing_scripted_animation(long unit_index);

/* Converts absolute health and shield values to fractions of their maxima, capped at 1. */
void __fastcall object_set_health_and_shield(long object_index, real body_vitality, real shield_vitality);

void __fastcall object_list_set_health_and_shield(long list_index, real body_vitality, real shield_vitality);

/* Plays a scripted animation on every unit in a list. When one fails, the units after it are left out and
   the result is false. */
bool __fastcall unit_list_play_scripted_animation(
	long list_index, long animation_graph_index, long animation_name, bool interpolate);

/* Requests a starting frame at 30 frames per second. Success means playback started, even if the channel
   lacks the graph or animation needed to set the frame. */
bool __fastcall unit_start_scripted_animation_at_frame(
	long unit_index, long animation_graph_index, long animation_name, bool interpolate, short frame);

#endif
