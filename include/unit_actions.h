/* How unit actions start, respond to animation events and end. */

#ifndef UNIT_ACTIONS_H
#define UNIT_ACTIONS_H

struct s_unit_action_state;
struct s_unit_request;
struct point2f;

// Calls the interruption handler even for an inactive action, then clears its bit.
void __fastcall unit_action_interrupt(long unit_index, long type);

// active records events just passed and keep records events still ahead.
// An actor melee attack ends on its last blow.
void __fastcall unit_action_on_animation_event(long unit_index, long name, long active, long keep);

void __fastcall unit_action_on_animation_end(long unit_index, long name, long *state_name, long *action_name);

/* Drops all actions of a unit without calling their handlers, and returns it to its idle animation. */
void __fastcall unit_action_reset(long unit_index);

bool __fastcall unit_action_animation_has_requested(long unit_index, bool *alternate, long name);
s_unit_action_state __fastcall unit_action_get_pose_mode(long unit_index);

bool __stdcall unit_action_weapon_reload(long unit_index, s_unit_request *request);

/* Keeps the reload active while the selected magazine is reloading or chambering. */
bool __stdcall unit_action_weapon_reload_update(long unit_index, long type);

/* Stops all reloads in that hand. A single-stage reload past halfway to its load event still adds rounds.
   The same test passes if both load timers are NONE. */
void __stdcall unit_action_weapon_reload_interrupted(long unit_index, long type);

bool __stdcall unit_action_play_weapon_animation(long unit_index, s_unit_request *request);

/* Only bipeds with grenades can throw. */
bool __stdcall unit_grenade_begin_throw(long unit_index, s_unit_request *request);

/* Creates the grenade on tick two and releases it on the first later tick at or past the animation event,
   or on tick three if there is no event. The action waits for the throw animation to end. */
bool __stdcall unit_action_throw_grenade_update(long unit_index, long type);

/* Releases a grenade that is already in the hand when the throw is broken off. */
void __stdcall unit_action_throw_grenade_interrupted(long unit_index, long type);

// Keeps the switch active until the old weapon has been put away.
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request);

/* Waits until the old weapon is put away, then draws the new one. If the weapon in the hand has become the
   desired one again, it is taken up again. */
bool __stdcall unit_action_advance_weapon_change(long unit_index, long type);

void __stdcall unit_action_weapon_switch_interrupted(long unit_index, long type);

/* Draws the new weapon when the animation that puts the old one away has ended. */
void __stdcall unit_action_weapon_switch_finished(long unit_index, long type);

// Transfers ammunition to an identical weapon in the other hand before dropping this one.
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request);

// Checks that the weapon is free and the requested hand can take it.
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request);

// Offers the unit's weapon to the player. If the player cannot take it, the unit gets it back.
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request);

/* Opens a vehicle (type 23, see vehicle_seat_request_opening) or a weapon that has just been deployed. */
bool __stdcall unit_action_begin_opening(long unit_index, s_unit_request *request);

/* Closes a vehicle (type 24, see vehicle_seat_request_closing). */
bool __stdcall unit_action_begin_closing(long unit_index, s_unit_request *request);

bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request);

// Rising and airborne attacks take precedence over the requested melee variant.
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request);

// A second attack can start at the secondary event or, without one, when the clip ends.
// Charging the primary trigger, throwing a grenade or a rough ride can block the attack.
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request);

// Applies damage on the strike tick. A lunge can lead into the strike before the motion ends.
bool __stdcall unit_action_melee_attack_update(long unit_index, long type);

void __stdcall unit_action_melee_attack_interrupted(long unit_index, long type);

// Hides the rider according to the seat and its damage region, then requests closure.
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long type);

/* For the first 0.2 seconds of entry, a biped pushes down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long type);

/* Gets into a vehicle's seat (type 28). While the entry animation runs, the vehicle's closing animation is
   held at its start. */
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request);

// Starts an exit unless the rider is already leaving, boarding or being ejected.
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request);

/* Finishes a vehicle exit with the stored hurry setting and the motion from the animation. */
void __stdcall unit_action_complete_dismount(long unit_index, long type);

/* Gets out of a vehicle at once, without an animation (type 30). */
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request);

/* Restarts a replaced exit animation. */
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long type);

// Starts boarding the target seat. If the rider will take control, open the seat and turn the view.
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request);

// A boarding seat can transfer the rider to the target seat after ejecting its occupant.
// Otherwise the rider simply leaves the boarding seat.
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long type);

/* For the first 0.2 seconds a boarding biped pushes down on a vehicle attached to another object. Requests
   ejection from the primary event frame onward, or immediately if there is no such event. */
bool __stdcall unit_action_vehicle_board_update(long unit_index, long type);

// Immediate ejection keeps the stored death request. Animated ejection records a new one.
bool __stdcall unit_action_vehicle_ejection(long unit_index, s_unit_request *request);

// Ejects the rider and forces a hard landing for a biped. Except on network clients,
// players must wait two seconds before entering another vehicle.
void __stdcall unit_action_finish_forced_dismount(long unit_index, long type);

/* Ends the ejection when its animation no longer plays. */
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long type);

// Chooses the axis and direction for vehicle_update_flip_recovery. The unit that flips
// the vehicle receives credit for damage it causes.
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request);

// Returns the current biped physics mode.
long __fastcall biped_get_physics_mode(long unit_index);

/* Starts to climb at a point (type 34): at once, which drops all other actions, or with an animation that
   leads into it. */
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request);

/* Runs when the animation that leads into a climb has ended: starts the climb where the animation has left
   the unit, and corrects its root node so that the body does not move. */
void __stdcall unit_action_vertical_entry_finished(long unit_index, long type);

// Ends a climb at the requested point and facing.
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request);

// From a peek, return to the corresponding cover pose in place.
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request);

// From cover, use the corresponding peek pose in place.
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request);

// Starts a named pose at the current position.
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request);

/* Leaves a pose (type 39) with the exit animation, or at once if the unit has none. */
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request);

/* Returns the unit to its normal idle stance when a pose or movement animation ends. */
void __stdcall unit_action_pose_exit_finished(long unit_index, long type);

/* Leaves a pose in order to fly (type 40). */
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request);

void __stdcall unit_action_resume_flight_finished(long unit_index, long type);

// Schedules the blow at the animation event. With no animation the unit turns to its aim instead.
bool __stdcall unit_action_smash_obstacle(long unit_index, s_unit_request *request);

/* Strikes the obstacle when the time is up, if it is still in front of the unit: applies the damage that
   the unit's definition has for it, upward and the way asked for. A biped also plays its impact effect. */
bool __stdcall unit_action_smash_obstacle_update(long unit_index, long type);

// Starts the vault at the requested point and facing.
bool __stdcall unit_action_vault_obstacle(long unit_index, s_unit_request *request);

// Starts the climb at the requested point and facing.
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request);

// Starts flight immediately or waits for the takeoff animation.
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request);

// Ends any landing in progress and switches the biped to flight.
void __fastcall biped_set_flying_physics(long unit_index);

/* Goes into the flying mode, with flying physics, when the takeoff animation has ended. */
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long type);

// If landing fails, a biped can return to idle. Only a successful fallback clears its actions
// and restores walking physics on this path.
bool __stdcall unit_action_land(long unit_index, s_unit_request *request);

/* Returns the unit to idle, and a biped to walking physics, when the landing animation has ended. */
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long type);

// A biped already moving under animation control skips the entry animation.
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request);

// Leaves the current pose before leaping toward the target.
bool __stdcall unit_action_leap_from_pose(long unit_index, s_unit_request *request);

/* Leaps to the point kept by unit_action_leap_from_pose. The first arc only gives the lowest speed that
   reaches it; the leap is made with 0.01 more. */
void __stdcall unit_action_leap_on_exit(long unit_index, long type);

// Turns to the requested heading while preparing to jump. Airborne bipeds skip preparation.
bool __stdcall unit_action_prepare_jump(long unit_index, s_unit_request *request);

/* Makes a biped jump when the animation that prepares it has ended. */
void __stdcall unit_action_jump_preparation_finished(long unit_index, long type);

// The variant selects both a marker and a hold animation. A nonpositive duration gives a two-second hold.
bool __stdcall unit_action_revival_hold(long unit_index, s_unit_request *request);

bool __stdcall unit_action_revival_hold_update(long unit_index, long type);
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request);

// Waits for the opening animation, then spawns the squad member unless the vehicle body is depleted.
bool __stdcall unit_action_squad_spawn_update(long unit_index, long type);

/* Schedules a weapon check for the flinch event (type 51), or one third of the way through the animation
   if it has no event. If neither animation starts, the check runs on the next update. */
bool __stdcall unit_action_start_flinch(long unit_index, s_unit_request *request);

// A flinch leaves melee weapons alone. For other weapons the unit tries to create a replacement
// from its melee settings and drops the primary weapon if creation fails.
bool __stdcall unit_action_resolve_weapon_loss(long unit_index, long type);

/* Plays the melee flurry (type 52), which actors use to taunt. Its event damages what is around the unit. */
bool __stdcall unit_action_melee_flurry(long unit_index, s_unit_request *request);

// Starts deployment and turns toward the requested horizontal direction.
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request);

/* Sets the weapon up at the event of the animation. The action also ends if another animation replaces it. */
bool __stdcall unit_action_plant_weapon_update(long unit_index, long type);

/* Sets the weapon up at the end of the animation if its event has not done so. */
void __stdcall unit_action_plant_weapon_finished(long unit_index, long type);

/* Stands a unit upright and turns it to a horizontal direction, unless it is attached to another object. */
void __fastcall unit_action_set_horizontal_facing(long unit_index, point2f const *facing);

// Sends heat changes to the unit and starts a fire blend even for a failed shot.
void __fastcall first_person_weapon_apply_state(long user_index, long state, long secondary, long weapon_index);

#endif
