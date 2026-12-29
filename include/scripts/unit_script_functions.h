/* Scripts can change health and movement, put riders in seats and take control of a unit's animation. */

#ifndef UNIT_SCRIPT_FUNCTIONS_H
#define UNIT_SCRIPT_FUNCTIONS_H

#include "base_definitions.h"

/* The ways out of a seat for unit_leave_seat_by_mode. A script gives the number. */
enum e_seat_exit_mode
{
	_seat_exit_normal = 0,
	_seat_exit_eject = 1,
	_seat_exit_eject_and_kill = 2,
	_seat_exit_hurried = 3
};

/* Set new maxima for living objects. Each meter starts full for a positive maximum and empty otherwise. */
void object_list_set_health_limits(long list_index, real maximum_body_vitality, real maximum_shield_vitality);

/* Tells whether the unit holds a weapon of this definition in either hand. Stowed weapons do not count.
   NONE for either argument gives false. */
bool unit_is_holding_weapon_type(long unit_index, long definition_index);

/* Disable or restore both the push from damage and the reaction animation for units in the list. */
void unit_list_set_hit_reactions_disabled(long list_index, bool disabled);

/* Have units delete discarded items instead of tossing them. This only sets the flag. */
void unit_list_set_delete_dropped_items(long list_index);

/* Sets or clears the unit's motion stopped flag. Either setting zeros linear velocity,
   preserves angular velocity and clears a biped's airborne flag. */
void unit_set_motion_stopped(long unit_index, bool stopped);

/* Allows the object function "living" to report one while the unit lives, or keeps it at zero. */
void unit_set_alive_value_exported(long unit_index, bool exported);

/* Fades normal camouflage in or out. The given seconds set the time for a full change in strength,
   with a minimum of one tick. A partial change takes the same number of ticks or fewer. Turning camouflage off also
   ends extended camouflage, which fades at its own rate. */
void unit_set_camouflage_over_time(long unit_index, bool enabled, real seconds);

/* Request the opening or closing animation on the unit and its variant children,
   the units that its model variant attaches to it. Request normal playback without a pause or an immediate finish. */
void unit_open(long unit_index);
void unit_close(long unit_index);

/* Returns true while the unit has an active squad spawn request, including while it opens.
   A missing or dead unit returns false. */
bool unit_is_spawning_squad(long unit_index);

/* Blend the unit's aim toward the raised or lowered weapon pose. An actor can fire with its weapon
   raised and holds fire with it lowered. Each input tick is 1/30 second. The blend lasts at most
   127 game ticks. A lowering time that rounds to one game tick or less leaves the weapon raised. */
void unit_aim_raise_weapon(long unit_index, short ticks);
void unit_aim_lower_weapon(long unit_index, short ticks);

/* Return true if the unit or any listed unit occupies a matching seat among the first 64 collected.
   Search the vehicle, then its variant children recursively. Skip dead units' own seats.
   Label NONE matches any seat. */
bool unit_is_in_vehicle_seat(long vehicle_index, long label, long unit_index);
bool vehicle_seat_has_unit_from_list(long vehicle_index, long label, long list_index);

/* Requests entry into the first free, compatible seat with this nonzero label on the vehicle itself.
   A living rider requests immediate exit if seated and must then have no parent. A refusal ends the search.
   Here and in vehicle_load_units_from_list, vehicles fit any seat. Other riders need an animation mode
   named by the seat label. Access rules still apply. */
void unit_enter_seat_with_label(long unit_index, long vehicle_index, long label);

/* Requests boarding of the target specified by the current seat. The nonzero label need only
   exist on the vehicle. Supply a valid unit and, on a vehicle, a valid current seat. */
void unit_board_seat_of_current_vehicle(long unit_index, long label);

/* Asks a seated unit to leave its seat. mode is an e_seat_exit_mode, and any other number does nothing.
   Both ejection requests leave the field vehicle_ejection.eject_immediately of the request uninitialized.
   If it is nonzero, the unit leaves at once. The previously saved death request determines whether the
   game marks the unit for death. Distributed clients do not carry out that death request. */
void unit_leave_seat_by_mode(long unit_index, short mode);

/* Requests compatible seats for listed units and returns the number accepted, zero for a dead or missing vehicle.
   Only seats empty at the start qualify. A rider with a parent requests immediate exit before each attempt.
   Load and unload filter the first 64 seats collected from the vehicle and its variant children.
   The low 16 bits of filter_range give the index of the first scenario seat filter, the high 16 the number
   of filters. A filter_range of NONE allows all seats. */
short vehicle_load_units_from_list(long vehicle_index, long filter_range, long list_index);

/* Request normal exits from filtered seats and return the number accepted.
   A dead vehicle's variant children still count. */
short vehicle_unload_riders(long vehicle_index, long filter_range);

/* Requests a melee strike from the first active local player if that player has a unit. */
void local_player_force_melee(void);

/* Controls whether a biped that stands still can play its turning animations. */
void biped_set_stationary_turn_disabled(long unit_index, bool disabled);

/* Controls whether players can enter the vehicle. */
void vehicle_set_player_entry_allowed(long unit_index, bool allowed);

/* Controls whether units outside the players' team (1) can hurt this unit in campaign.
   The attacker's gunner supplies the team if present. Damage without a unit owner skips the test. */
void unit_set_only_hurt_by_player_team(long unit_index, bool only_player_team);

/* Start a scripted animation from the graph of available clips and return true if playback starts.
   The base animation supplies the whole-body pose. An overlay plays on top of it. Playback keeps
   the unit active and can blend from its old pose. With an attachment other than NONE, the unit
   leaves its parent, starts at the origin and follows the object's first node while it exists.
   A failed start can still end the previous scripted animation. */
bool unit_start_scripted_animation(long unit_index, long animation_graph_index, long animation_name, bool interpolate,
	long attached_object_index, bool loop);

/* End scripted playback, if active, try to restore the model graph and request idle.
   mode_name is the mode, a stance or seat, for idle. _string_id_current selects _animation_mode_after_script. */
void unit_end_scripted_animation(long unit_index, long mode_name);

/* Returns seconds left in the scripted base clip at 30 frames per second, or zero without one.
   Ignores playback speed, freezing and looping. */
real unit_scripted_animation_get_time_left(long unit_index);

/* Returns true if the base channel holds a valid clip and its current action is scripted playback,
   even on a frozen final pose. An overlay alone does not count. */
bool unit_has_scripted_base_animation(long unit_index);

/* Sets health and shields from absolute values. Each becomes a fraction of its maximum, capped at 1.
   A nonpositive maximum gives zero. Crossing from positive to zero or below marks the meter depleted.
   Objects whose bodies are already depleted keep their old values. */
void __fastcall object_set_health_and_shield(long object_index, real body_vitality, real shield_vitality);

/* Apply the same absolute health and shield values to the objects in the list.
   Objects whose bodies are already depleted keep their old values. */
void __fastcall object_list_set_health_and_shield(long list_index, real body_vitality, real shield_vitality);

/* Try to start the scripted animation on each unit in the list and return true if all starts succeed.
   The first failure makes the result false and prevents later units from starting. */
bool __fastcall unit_list_play_scripted_animation(
	long list_index, long animation_graph_index, long animation_name, bool interpolate);

/* Start a scripted animation and return true if playback starts.
   Try to set the given frame on the base channel, even when the new animation is an overlay.
   Frames count at 30 per second. Playback still succeeds if the base channel lacks the graph
   or animation needed to set the frame. */
bool __fastcall unit_start_scripted_animation_at_frame(
	long unit_index, long animation_graph_index, long animation_name, bool interpolate, short frame);

#endif
