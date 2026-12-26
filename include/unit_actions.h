/* Unit requests start weapon, vehicle and movement actions. A start handler reports success.
   An update returns true to ask for another tick. Returning false clears the active bit without
   calling the finish handler. An animation can finish a request between updates. */

#ifndef UNIT_ACTIONS_H
#define UNIT_ACTIONS_H

// The pose mode keeps its constructor and returns by value to match the original's code.
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state)
	{
	}
};

struct s_unit_request;
struct point2f;

/* Calls the interruption handler even for an inactive action, then clears its bit. */
void __fastcall unit_action_interrupt(long unit_index, long request_type);

/* Both event arguments are masks. A melee event deals area damage on landing, in a flurry or
   during a melee request. The last such event ends the melee request. */
void __fastcall unit_action_on_animation_event(
	long unit_index, long animation_name, long passed_events, long remaining_events);

/* Finish the matching request and adjust the proposed next state and action. An overlay passes
   NULL for both names so the base animation stays in place. */
void __fastcall unit_action_on_animation_end(long unit_index, long animation_name, long *state_name, long *action_name);

/* Drops all actions of a unit without calling their handlers, and returns it to its idle animation. */
void __fastcall unit_action_reset(long unit_index);

/* Look for an overlay or action in the current mode. Supplying use_default_mode also permits a
   second search after a script. The flag is true only if the default mode supplied the animation. */
bool __fastcall unit_action_animation_has_requested(long unit_index, bool *use_default_mode, long animation_name);

/* Return the pose the next exit animation will leave. */
s_unit_action_state __fastcall unit_action_get_pose_mode(long unit_index);

/* Reload the requested hand and magazine unless the current action or a rough ride blocks it.
   A staged reload starts its own animation. */
bool __stdcall unit_action_weapon_reload(long unit_index, s_unit_request *request);

/* Keeps the reload active while the selected magazine is reloading or chambering. */
bool __stdcall unit_action_weapon_reload_update(long unit_index, long request_type);

/* Stops all reloads in that hand. A single-stage reload past halfway to its load event still adds rounds.
   The same test passes if both load timers are NONE. */
void __stdcall unit_action_weapon_reload_interrupted(long unit_index, long request_type);

/* The request selects a barrel, magazine or trigger. Both hands use the default channel for
   firing and skip the overlay blend. Other offhand requests use the second channel. */
bool __stdcall unit_action_play_weapon_animation(long unit_index, s_unit_request *request);

/* Require a biped with a grenade. A held weapon can block the throw. A boarding seat needs a
   grenade marker. An immediate throw supplies its own origin and direction and returns false
   even on release. Only starting the timed throw returns true. */
bool __stdcall unit_grenade_begin_throw(long unit_index, s_unit_request *request);

/* Creates the grenade on tick two and releases it on the first later tick at or past the animation event,
   or on tick three if there is no event. The action waits for the throw animation to end. */
bool __stdcall unit_action_throw_grenade_update(long unit_index, long request_type);

/* Releases a grenade that is already in the hand when the throw is broken off. */
void __stdcall unit_action_throw_grenade_interrupted(long unit_index, long request_type);

/* Keeps the switch active until the old weapon is put away. An immediate switch shortens
   the holster. A silent switch also skips the draw delay. */
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request);

/* Waits until the old weapon is put away, then draws the new one. If the weapon in the hand has become the
   desired one again, it is taken up again. */
bool __stdcall unit_action_advance_weapon_change(long unit_index, long request_type);

/* Skip the rest of the holster animation and draw the requested weapon. */
void __stdcall unit_action_weapon_switch_interrupted(long unit_index, long request_type);

/* Draws the new weapon when the animation that puts the old one away has ended. */
void __stdcall unit_action_weapon_switch_finished(long unit_index, long request_type);

/* Merge ammunition into an identical weapon in the other hand before dropping this one.
   Only a primary drop can select a replacement. */
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request);

/* Pick up an unheld weapon if the requested hand can take it. Both best-weapon modes require
   an empty primary hand. Return true only if the unit takes the weapon. */
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request);

/* Offer the primary weapon to the player. Return true if the player takes it, even if the unit
   cannot take the player's weapon in exchange. On refusal, try to put the offer back in hand. */
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request);

/* Open a vehicle or a newly deployed weapon. Opening and closing succeed if the unit or any
   variant child plays the animation. The request can finish it immediately or hold it paused. */
bool __stdcall unit_action_begin_opening(long unit_index, s_unit_request *request);

/* Close a vehicle with the same playback options as opening. */
bool __stdcall unit_action_begin_closing(long unit_index, s_unit_request *request);

/* Play the requested animation once, switching to the default mode if needed. A free unit
   can also turn to the supplied heading. */
bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request);

/* Rising and airborne attacks take precedence over the requested melee variant. */
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request);

/* The secondary event lets the next attack start before the current clip ends.
   A charging or charged trigger, a throw or a rough ride can block the attack. */
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request);

/* Applies damage on the strike tick. A lunge can lead into the strike before the motion ends. */
bool __stdcall unit_action_melee_attack_update(long unit_index, long request_type);

/* Forget the strike so the next attack starts a new combination. */
void __stdcall unit_action_melee_attack_interrupted(long unit_index, long request_type);

/* Hides the rider according to the seat and its damage region, then requests closure. */
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long request_type);

/* For the first 0.2 seconds of entry, a biped pushes down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long request_type);

/* Gets into a vehicle's seat. While the entry animation runs, the vehicle's closing animation is
   held at its start. */
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request);

/* Starts an exit unless the rider is already leaving, boarding or being ejected. */
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request);

/* Finishes a vehicle exit with the stored hurry setting and the motion from the animation. */
void __stdcall unit_action_complete_dismount(long unit_index, long request_type);

/* Leaves the vehicle without an animation. Returns true even if the unit has already left. */
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request);

/* Restart a replaced exit animation. For the first 0.2 seconds a biped also pushes on the vehicle.
   The animation ends the request, so this update always returns true. */
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long request_type);

/* Starts boarding the target seat. If the rider will take control, open the seat and turn the view. */
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request);

/* With a target seat, either take it after ejecting its occupant or leave the vehicle.
   Without a target, keep the rider in the boarding seat. */
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long request_type);

/* For the first 0.2 seconds a boarding biped pushes down on a vehicle attached to another object. Requests
   ejection from the primary event frame onward, or immediately if there is no such event. */
bool __stdcall unit_action_vehicle_board_update(long unit_index, long request_type);

/* Immediate ejection keeps the stored death request. Animated ejection records a new one. */
bool __stdcall unit_action_vehicle_ejection(long unit_index, s_unit_request *request);

/* Force a hard landing for an ejected biped. The two-second ban on vehicle entry
   applies to players except on distributed clients. */
void __stdcall unit_action_finish_forced_dismount(long unit_index, long request_type);

/* Ends the ejection when its animation no longer plays. */
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long request_type);

/* Chooses the axis and direction for vehicle_update_flip_recovery. The unit that flips
   the vehicle receives credit for damage it causes. */
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request);

/* Returns the current biped physics mode. */
long __fastcall biped_get_physics_mode(long unit_index);

/* An immediate climb drops all other actions. Otherwise the unit plays an animation that
   leads into it. */
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request);

/* Start climbing where the entry animation left the unit. Adjust the root node to keep the body in place. */
void __stdcall unit_action_vertical_entry_finished(long unit_index, long request_type);

/* Ends a climb at the requested point and facing. */
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request);

/* From a peek, return to the corresponding cover pose in place. */
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request);

/* From cover, use the corresponding peek pose in place. */
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request);

/* Starts a named pose at the current position. */
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request);

/* Return true only if the exit animation starts. Without that animation, leave the pose at once
   and return false. A unit already out of its pose also returns false. */
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request);

/* Returns the unit to its normal idle stance when a pose or movement animation ends. */
void __stdcall unit_action_pose_exit_finished(long unit_index, long request_type);

/* Request flight when the exit animation ends. */
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request);

/* Restore the flying pose and switch a biped to flight physics. */
void __stdcall unit_action_resume_flight_finished(long unit_index, long request_type);

/* Schedule the blow at the primary event, or after 0.8 seconds if the clip has no event.
   If the animation cannot start, turn toward the aim and strike on the second update. */
bool __stdcall unit_action_smash_obstacle(long unit_index, s_unit_request *request);

/* If the obstacle is still ahead on the strike tick, damage it and push it up and in the requested
   direction. A biped also plays its impact effect. */
bool __stdcall unit_action_smash_obstacle_update(long unit_index, long request_type);

/* Starts the vault at the requested point and facing. */
bool __stdcall unit_action_vault_obstacle(long unit_index, s_unit_request *request);

/* Starts the climb at the requested point and facing. */
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request);

/* Starts flight immediately or waits for the takeoff animation. */
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request);

/* Ends any landing in progress and switches the biped to flight. */
void __fastcall biped_set_flying_physics(long unit_index);

/* Goes into the flying mode, with flying physics, when the takeoff animation has ended. */
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long request_type);

/* If landing fails, a biped can return to idle. Only a successful fallback clears its actions
   and restores walking physics on this path. */
bool __stdcall unit_action_land(long unit_index, s_unit_request *request);

/* Returns the unit to idle, and a biped to walking physics, when the landing animation has ended. */
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long request_type);

/* A biped already moving under animation control skips the entry animation. */
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request);

/* Leaves the current pose before leaping toward the target. */
bool __stdcall unit_action_leap_from_pose(long unit_index, s_unit_request *request);

/* Leap to the stored target at 0.01 above the minimum speed that reaches it. */
void __stdcall unit_action_leap_on_exit(long unit_index, long request_type);

/* Turns to the requested heading while preparing to jump. Airborne bipeds skip preparation. */
bool __stdcall unit_action_prepare_jump(long unit_index, s_unit_request *request);

/* Makes a biped jump when the animation that prepares it has ended. */
void __stdcall unit_action_jump_preparation_finished(long unit_index, long request_type);

/* Variant 0 or 1 selects the required marker and hold animation. A nonpositive tick count
   gives a two-second hold. */
bool __stdcall unit_action_revival_hold(long unit_index, s_unit_request *request);

/* Play the release when the hold expires. A change of animation ends the hold without a release. */
bool __stdcall unit_action_revival_hold_update(long unit_index, long request_type);

/* Save the squad and placement. Open a closing vehicle first, otherwise start the spawn animation. */
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request);

/* Waits for the opening animation, then spawns the squad member unless the vehicle body is depleted. */
bool __stdcall unit_action_squad_spawn_update(long unit_index, long request_type);

/* Schedules a weapon check for the flinch event, or one third of the way through the animation
   if it has no event. If neither animation starts, the check runs on the next update. */
bool __stdcall unit_action_start_flinch(long unit_index, s_unit_request *request);

/* A flinch leaves melee weapons alone. For other weapons the unit tries to create a replacement
   from its melee settings and drops the primary weapon if creation fails. */
bool __stdcall unit_action_resolve_weapon_loss(long unit_index, long request_type);

/* Plays the melee flurry, which actors use to taunt. Its event damages what is around the unit. */
bool __stdcall unit_action_melee_flurry(long unit_index, s_unit_request *request);

/* Starts deployment and turns toward the requested horizontal direction. */
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request);

/* Sets the weapon up at the event of the animation. The action also ends if another animation replaces it. */
bool __stdcall unit_action_plant_weapon_update(long unit_index, long request_type);

/* Sets the weapon up at the end of the animation if its event has not done so. */
void __stdcall unit_action_plant_weapon_finished(long unit_index, long request_type);

/* Stands a unit upright and turns it to a horizontal direction, unless it is attached to another object. */
void __fastcall unit_action_set_horizontal_facing(long unit_index, point2f const *facing);

/* Play the first-person weapon state. For a local player with a unit, also send heat changes
   to the unit and start a fire blend even for a failed shot. */
void __fastcall first_person_weapon_apply_state(long user_index, long state, long hand, long weapon_index);

#endif
