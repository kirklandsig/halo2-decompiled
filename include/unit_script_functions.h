/* Scripts can change health and movement, put riders in seats and take control of a unit's animation. */

#ifndef UNIT_SCRIPT_FUNCTIONS_H
#define UNIT_SCRIPT_FUNCTIONS_H

#include "base_definitions.h"

/* Set new maxima for living objects. Each meter starts full for a positive maximum and empty otherwise. */
void object_list_set_health_limits(long list_index, real maximum_body_vitality, real maximum_shield_vitality);

/* Check both hands, skipping stowed weapons. NONE for either argument gives false. */
bool unit_is_holding_weapon_type(long unit_index, long definition_index);

/* Suppress both the push from damage and the reaction animation for units in the list. */
void unit_list_set_hit_reactions_disabled(long list_index, bool disabled);

/* Have units delete discarded items instead of tossing them. This only sets the flag. */
void unit_list_set_delete_dropped_items(long list_index);

/* Both setting and clearing the flag zero velocity and clear a biped's airborne flag. */
void unit_set_motion_stopped(long unit_index, bool stopped);

/* Allow the living function to report one while the unit lives, or suppress it. */
void unit_set_alive_value_exported(long unit_index, bool exported);

/* Fade in or out over at least one game tick. */
void unit_set_camouflage_over_time(long unit_index, bool enabled, real seconds);

/* Request the opening or closing animation at normal speed. */
void unit_open(long unit_index);
void unit_close(long unit_index);

/* A missing or dead unit returns false. */
bool unit_is_spawning_squad(long unit_index);

/* Each tick here is 1/30 second. The blend lasts at most 127 game ticks.
   An actor can fire with its weapon raised and holds fire when lowered. */
void unit_aim_raise_weapon(long unit_index, short ticks);
void unit_aim_lower_weapon(long unit_index, short ticks);

/* Check seats on the vehicle and its variant children. For both queries, label NONE matches any seat. */
bool unit_is_in_vehicle_seat(long vehicle_index, long label, long unit_index);
bool vehicle_seat_has_unit_from_list(long vehicle_index, long label, long list_index);

/* With a nonzero label, a living rider first requests immediate exit. Only a unit without a parent
   then tries the first free compatible seat with that label on the vehicle itself. Stop even on refusal. */
void unit_enter_seat_with_label(long unit_index, long vehicle_index, long label);

/* A nonzero label must exist on the vehicle. The current seat determines which seat to board. */
void unit_board_seat_of_current_vehicle(long unit_index, long label);

/* For a seated unit, 0 requests normal exit, 1 ejection, 2 ejection with death and 3 hurried exit.
   Other modes do nothing. Both ejection requests leave eject_immediately uninitialized.
   Immediate ejection uses the previously saved death request. */
void unit_leave_seat_by_mode(long unit_index, short mode);

/* Try free compatible seats on the vehicle and its variant children until each rider gets in or
   runs out of seats. A rider with a parent requests immediate exit before each attempt.
   Return the number of accepted entries.
   Both load and unload use the scenario filter range from unit_seat_is_allowed, or NONE for all seats. */
short vehicle_load_units_from_list(long vehicle_index, long filter_range, long list_index);

/* Request normal exits and return the number accepted. */
short vehicle_unload_riders(long vehicle_index, long filter_range);

/* Request a strike from the first active local player if that player has a unit. */
void local_player_force_melee(void);

void biped_set_stationary_turn_disabled(long unit_index, bool disabled);
void vehicle_set_player_entry_allowed(long unit_index, bool allowed);

/* In campaign, restrict damage from units to the players' team (1). A gunner supplies the
   attacking vehicle's team for this test. Damage without a unit owner still gets through. */
void unit_set_only_hurt_by_player_team(long unit_index, bool only_player_team);

/* Return true if the graph starts playback. Keep the unit active and optionally blend from its old pose.
   With an attached object other than NONE, detach the unit and play in that object's frame. */
bool unit_start_scripted_animation(long unit_index, long animation_graph_index, long animation_name, bool interpolate,
	long attached_object_index, bool loop);

/* Restore the model graph and idle pose if a script controls the unit. The current mode name
   (_string_id_current) selects the default mode after scripted playback. */
void unit_end_scripted_animation(long unit_index, long mode_name);

/* Seconds left on the scripted base channel, or zero if absent. An overlay alone does not count. */
real unit_scripted_animation_get_time_left(long unit_index);

/* Check the base channel for a valid animation in the scripted set. */
bool unit_is_playing_scripted_animation(long unit_index);

/* Skip depleted bodies. Convert absolute values to fractions capped at 1, using zero for a
   nonpositive maximum. Crossing from positive to zero or below marks the meter depleted. */
void __fastcall object_set_health_and_shield(long object_index, real body_vitality, real shield_vitality);

/* Apply the same absolute health and shield values to each object in the list. */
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
