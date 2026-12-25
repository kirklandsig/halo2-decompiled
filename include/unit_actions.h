/* How unit actions start, respond to animation events and end. */

#ifndef UNIT_ACTIONS_H
#define UNIT_ACTIONS_H

struct s_unit_action_state;
struct s_unit_request;
struct point2f;

/* Breaks an action off: calls its interrupted handler, even if it was not active, then clears its bit. */
void __fastcall unit_action_interrupt(long unit_index, long type);

/* Handles the events of a unit's animations. active has a bit for each kind of event just passed and keep
   for each kind still ahead; bit 0 is a blow. */
void __fastcall unit_action_on_animation_event(long unit_index, long name, long active, long keep);

void __fastcall unit_action_on_animation_end(long unit_index, long name, long *state_name, long *action_name);

/* Drops all actions of a unit without calling their handlers, and returns it to its idle animation. */
void __fastcall unit_action_reset(long unit_index);

bool __fastcall unit_action_animation_has_requested(long unit_index, bool *alternate, long name);
s_unit_action_state __fastcall unit_action_get_pose_mode(long unit_index);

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

/* Switches the weapon in the first hand (type 8) or the second (type 18) to that of the desired slot. The
   action stays active while the old weapon is being put away. */
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request);

/* Waits until the old weapon is put away, then draws the new one. If the weapon in the hand has become the
   desired one again, it is taken up again. */
bool __stdcall unit_action_advance_weapon_change(long unit_index, long type);

void __stdcall unit_action_weapon_switch_interrupted(long unit_index, long type);

/* Draws the new weapon when the animation that puts the old one away has ended. */
void __stdcall unit_action_weapon_switch_finished(long unit_index, long type);

/* Drops the weapon in the first hand (type 9) or the second (type 19) and draws the one of the desired
   slot. */
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request);

/* Picks up a weapon that nobody holds (type 20), if unit_get_weapon_pickup_options allows the way that the
   mode asks for. */
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request);

/* Gives the weapon of a unit without a player to a player's unit and takes that one's weapon for it (type
   21; the player is at +4 of the request). */
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request);

/* Opens a vehicle (type 23, see vehicle_seat_request_opening) or a weapon that has just been deployed. */
bool __stdcall unit_action_begin_opening(long unit_index, s_unit_request *request);

/* Closes a vehicle (type 24, see vehicle_seat_request_closing). */
bool __stdcall unit_action_begin_closing(long unit_index, s_unit_request *request);

bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request);

/* Starts an actor's melee attack (type 26). */
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request);

/* Allows another player melee attack (type 27) from the secondary event onward, or only after the attack
   ends if it has no such event. */
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request);

/* Runs a melee attack: strikes at its damage tick, and goes on to the attack that follows, if any, when
   its time is up. */
bool __stdcall unit_action_melee_attack_update(long unit_index, long type);

void __stdcall unit_action_melee_attack_interrupted(long unit_index, long type);

/* Requests closure after seating. */
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long type);

/* For the first 0.2 seconds of entry, a biped pushes down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long type);

/* Gets into a vehicle's seat (type 28). While the entry animation runs, the vehicle's closing animation is
   held at its start. */
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request);

/* Gets out of a vehicle (type 29), unless the unit is getting out, boarding or being thrown out already.
   The byte at +4 of the request makes the exit hurried. */
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request);

/* Finishes a vehicle exit with the stored hurry setting and the motion from the animation. */
void __stdcall unit_action_complete_dismount(long unit_index, long type);

/* Gets out of a vehicle at once, without an animation (type 30). */
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request);

/* Restarts a replaced exit animation. */
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long type);

/* Boards the seat of the vehicle that the unit's boarding seat is for (type 31; +0x3e of the seat names
   it). */
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request);

/* Ends a boarding. If the boarding seat has flag 13, the occupant is thrown out and the unit takes the
   seat; otherwise the unit only leaves its own. */
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long type);

/* For the first 0.2 seconds a boarding biped pushes down on a vehicle attached to another object. Requests
   ejection from the primary event frame onward, or immediately if there is no such event. */
bool __stdcall unit_action_vehicle_board_update(long unit_index, long type);

/* Ejects a rider (type 32). */
bool __stdcall unit_action_vehicle_ejection(long unit_index, s_unit_request *request);

/* Ejects the rider with the stored death request and forces a hard landing for a biped. Outside game mode 4, a
   player cannot enter a vehicle again for two seconds. */
void __stdcall unit_action_finish_forced_dismount(long unit_index, long type);

/* Ends the ejection when its animation no longer plays. */
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long type);

/* Turns an overturned vehicle back over (type 33); vehicle_update_flip_recovery does the turning. */
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request);

/* Returns the physics mode of a biped: 1 walking, 2 flying, 3 a ragdoll, 4 moved by an animation, 5
   climbing, 6 a melee lunge. */
long __fastcall biped_get_physics_mode(long unit_index);

/* Starts to climb at a point (type 34): at once, which drops all other actions, or with an animation that
   leads into it. */
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request);

/* Runs when the animation that leads into a climb has ended: starts the climb where the animation has left
   the unit, and corrects its root node so that the body does not move. */
void __stdcall unit_action_vertical_entry_finished(long unit_index, long type);

/* Ends a climb with an animation (type 35), to the point at +0x14 and the facing at +8 of the request. */
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request);

/* Takes cover (type 36). */
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request);

/* Peeks from cover (type 37). */
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request);

/* Goes into a pose where the unit is (type 38): the pose mode is at +4 of the request, the animation mode
   at +8. */
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request);

/* Leaves a pose (type 39) with the exit animation, or at once if the unit has none. */
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request);

/* Returns the unit to its normal idle stance when a pose or movement animation ends. */
void __stdcall unit_action_pose_exit_finished(long unit_index, long type);

/* Leaves a pose in order to fly (type 40). */
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request);

void __stdcall unit_action_resume_flight_finished(long unit_index, long type);

/* Starts to smash an obstacle (type 41): the way it goes is at +4 of the request (0 ahead, 1 left, 2
   right), its object at +8. */
bool __stdcall unit_action_smash_obstacle(long unit_index, s_unit_request *request);

/* Strikes the obstacle when the time is up, if it is still in front of the unit: applies the damage that
   the unit's definition has for it, upward and the way asked for. A biped also plays its impact effect. */
bool __stdcall unit_action_smash_obstacle_update(long unit_index, long type);

/* Vaults over an obstacle (type 42), from the point at +4 and with the facing at +0x10 of the request. */
bool __stdcall unit_action_vault_obstacle(long unit_index, s_unit_request *request);

/* Climbs onto an obstacle (type 43), from the point at +4 and with the facing at +0x10 of the request. */
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request);

/* Takes off to fly (type 44): at once if the byte at +4 of the request is set, else with an animation. */
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request);

/* Puts a biped in physics mode 2, to fly. A landing under way ends. */
void __fastcall biped_set_flying_physics(long unit_index);

/* Goes into the flying mode, with flying physics, when the takeoff animation has ended. */
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long type);

/* Lands a flying unit (type 47) at the point at +4 with the facing at +0x10. */
bool __stdcall unit_action_land(long unit_index, s_unit_request *request);

/* Returns the unit to idle, and a biped to walking physics, when the landing animation has ended. */
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long type);

/* Perches (type 45) at the point at +8 and with the facing at +0x14 of the request. */
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request);

/* Leaves a pose in order to leap to the point at +4 of the request (type 46). */
bool __stdcall unit_action_leap_from_pose(long unit_index, s_unit_request *request);

/* Leaps to the point kept by unit_action_leap_from_pose. The first arc only gives the lowest speed that
   reaches it; the leap is made with 0.01 more. */
void __stdcall unit_action_leap_on_exit(long unit_index, long type);

/* Plays the animation that prepares a jump (type 48), not for a biped in the air. If the byte at +4 of the
   request is set, the unit turns to the direction at +8. */
bool __stdcall unit_action_prepare_jump(long unit_index, s_unit_request *request);

/* Makes a biped jump when the animation that prepares it has ended. */
void __stdcall unit_action_jump_preparation_finished(long unit_index, long type);

/* Holds a unit in one of two animations for a time (type 49). actor_initialize_parent requests this after
   revival. */
bool __stdcall unit_action_revival_hold(long unit_index, s_unit_request *request);

bool __stdcall unit_action_revival_hold_update(long unit_index, long type);
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request);

/* Waits until the vehicle is open, plays the spawn animation, and when its time is up spawns the squad
   member, unless bit 2 at +0x10a says that the vehicle's body is used up. */
bool __stdcall unit_action_squad_spawn_update(long unit_index, long type);

/* Schedules a weapon check for the flinch event (type 51), or one third of the way through the animation
   if it has no event. If neither animation starts, the check runs on the next update. */
bool __stdcall unit_action_start_flinch(long unit_index, s_unit_request *request);

/* Leaves an empty hand or melee weapon alone. Otherwise tries to create the replacement in the actor's
   melee settings at +0x3c. If none is specified or creation fails, the unit drops its primary weapon. */
bool __stdcall unit_action_resolve_weapon_loss(long unit_index, long type);

/* Plays the melee flurry (type 52), which actors use to taunt. Its event damages what is around the unit. */
bool __stdcall unit_action_melee_flurry(long unit_index, s_unit_request *request);

/* Starts to deploy the unit's weapon (type 53). If the byte at +4 of the request is set, the unit turns to
   the direction at +8. */
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request);

/* Sets the weapon up at the event of the animation. The action also ends if another animation replaces it. */
bool __stdcall unit_action_plant_weapon_update(long unit_index, long type);

/* Sets the weapon up at the end of the animation if its event has not done so. */
void __stdcall unit_action_plant_weapon_finished(long unit_index, long type);

/* Stands a unit upright and turns it to a horizontal direction, unless it is attached to another object. */
void __fastcall unit_action_set_horizontal_facing(long unit_index, point2f const *facing);

/* Puts a user's first person weapon in a state. Overheating (14) and recovering (15) also go to the unit
   as requests, and a shot, fired or failed (states 1 to 4), sets 0.3 seconds of the fire blend for that
   hand. */
void __fastcall first_person_weapon_apply_state(long user_index, long state, long secondary, long weapon_index);

#endif
