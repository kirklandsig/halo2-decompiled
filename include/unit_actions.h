/* Declares the handlers for a unit's weapon, vehicle and movement requests, the animation callbacks,
   and helpers for first-person weapons and biped physics.
   Start at unit_request_dispatch in unit_request_dispatch.cpp. It picks a start handler by request type.
   The handler takes the request and reports success. For actions that stay active, see
   unit_action_advance_active_requests in unit_request_ticks.cpp. Each tick it calls the update handler
   if there is one. Update handlers take a request type and return true to ask for another tick.
   Returning false clears the active bit without calling the finish handler. An animation can finish
   a request between updates.
   The names of an animation are a mode, such as crouched, flying or a seat's label, and an action within it.
   The primary event of an animation is the moment of a blow or a release.
   A tag is a definition stored in the map. An actor controls a unit for the game's AI. */

#ifndef UNIT_ACTIONS_H
#define UNIT_ACTIONS_H

/* The kind of pose a unit is in (e_unit_pose in unit_request_dispatch.h). It has a constructor and is returned
   by value to match the original's code. */
struct s_unit_pose_mode
{
	short value;
	s_unit_pose_mode(short pose_mode) : value(pose_mode)
	{
	}
};

struct s_unit_request;
struct point2f;

/* Breaks an action off: calls its interruption handler, if it has one, and clears its active bit. Both happen
   even if the action is not active. */
void __fastcall unit_action_interrupt(long unit_index, long request_type);

/* Handles the blows in a unit's attack animations. Both event arguments are masks of the animation's events.
   The primary event of a landing attack or a flurry can damage what is around the unit, except on distributed
   clients, the machines of a network game that leave such outcomes to the host. A melee animation needs an
   active melee request for this. Its last primary event ends that request. */
void __fastcall unit_action_on_animation_event(
	long unit_index, long animation_name, long passed_events, long remaining_events);

/* Handles the end of an animation and can change the proposed next mode and action.
   If the base animation is a seat entry, its mode selects the action to finish, even when
   an overlay ends. Otherwise the name of the ending animation selects the action.
   An overlay plays on top of the base animation. It passes NULL for both names so it
   receives no replacement for the base animation. */
void __fastcall unit_action_on_animation_end(long unit_index, long animation_name, long *mode_name, long *action_name);

/* Drops all actions of a unit without calling their handlers, and returns it to its idle animation. */
void __fastcall unit_action_reset(long unit_index);

/* Returns true if the unit has the requested overlay or base animation in its current mode
   or finds it in the optional search of the default mode.
   Supplying use_default_mode permits that search while the unit is in the mode it has after a script.
   The flag is true only if that search finds the animation. */
bool __fastcall unit_action_animation_has_requested(long unit_index, bool *use_default_mode, long animation_name);

/* Returns the unit's current pose mode. */
s_unit_pose_mode __fastcall unit_action_get_pose_mode(long unit_index);

/* Requests a reload in either hand and returns true if the selected magazine starts reloading.
   The current action can block it. So can a rough ride, one that accelerates the unit beyond
   the action_limit of its seat or, on foot, of its own tag. A reload in several steps starts
   its own animation. */
bool __stdcall unit_action_weapon_reload(long unit_index, s_unit_request *request);

/* Returns true while the selected magazine is busy reloading or chambering a round.
   This includes pauses between reload stages and the wait before chambering. */
bool __stdcall unit_action_weapon_reload_update(long unit_index, long request_type);

/* Stops all reloads in that hand. A single-stage reload past halfway to its load event still adds rounds.
   The same test passes if both load timers are NONE. */
void __stdcall unit_action_weapon_reload_interrupted(long unit_index, long request_type);

/* Requests a weapon animation and returns true if it starts or its name matches the current
   base request. The base can play a different clip under that name.
   The animation shows firing, chambering, charging, overheating or recovery. The request selects
   the hand and the barrel, magazine or trigger. Both hands use the default channel for firing
   and skip the overlay blend. Other offhand requests use the second channel. */
bool __stdcall unit_action_play_weapon_animation(long unit_index, s_unit_request *request);

/* Attempts to throw the selected grenade and returns true only if a timed throw starts.
   The biped requests a drop of the offhand weapon before throwing. A held weapon can block the throw.
   A boarding seat needs a grenade marker. An immediate throw supplies its own origin and direction
   and returns false even on release. */
bool __stdcall unit_grenade_begin_throw(long unit_index, s_unit_request *request);

/* Advances the throw and returns true while the grenade or its animation still needs an update.
   Creates the grenade on tick two. Releases it on the first later tick at or past the animation
   event, or on tick three if there is no event. After release or failed creation, a later update
   returns false once neither throw name matches an action overlay or the requested base animation.
   A paused animation still counts. */
bool __stdcall unit_action_throw_grenade_update(long unit_index, long request_type);

/* Releases a grenade that is already in the hand when the throw is broken off. */
void __stdcall unit_action_throw_grenade_interrupted(long unit_index, long request_type);

/* Requests a weapon switch for either hand and returns true if the unit accepts the switch.
   The switch stays active while the old weapon is being put away. An immediate switch skips this wait.
   The hand can stay empty if the desired weapon cannot be drawn. If the new weapon is drawn in this
   call, a silent switch also skips the draw delay. */
bool __stdcall unit_action_weapon_switch(long unit_index, s_unit_request *request);

/* Advances a weapon switch and returns true while it is pending, including when another action blocks it.
   Returns false after trying to draw the new weapon or cancelling the switch. If the old weapon is wanted
   again, the unit tries to stop putting it away. */
bool __stdcall unit_action_advance_weapon_change(long unit_index, long request_type);

/* Completes an interrupted switch if it is still active. Skips the rest of the holster animation and
   tries to draw the requested weapon. The hand can stay empty if the draw fails. */
void __stdcall unit_action_weapon_switch_interrupted(long unit_index, long request_type);

/* Stows the old weapon when its animation ends and tries to draw the new one.
   A slot already in use by the other hand leaves this hand empty. */
void __stdcall unit_action_weapon_switch_finished(long unit_index, long request_type);

/* Drops the selected hand's weapon and returns true if that hand held a weapon.
   First merges its ammunition into an identical weapon in the other hand.
   Only a primary drop can select a replacement. A drop can delete the weapon. */
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request);

/* Tries to pick up an unheld weapon in the requested hand and returns true if the unit takes it.
   Both best-weapon modes require an empty primary hand.
   A failed pickup can still drop a weapon. */
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request);

/* Offers the unit's primary weapon to a player and returns true if the player takes it.
   The trade succeeds even if the unit cannot take the player's weapon in exchange.
   On refusal, the unit tries to put the offered weapon back in hand. */
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request);

/* Requests opening and returns true if the unit or any of its variant children plays the opening animation.
   The unit can be a vehicle or a weapon that has just been set up. A variant child is a part
   that the model variant attaches to the unit. Opening and closing can finish matching animations
   immediately on the unit and its immediate children, or pause playing channels on the unit. */
bool __stdcall unit_action_begin_opening(long unit_index, s_unit_request *request);

/* Requests closing and returns true if the unit or any of its variant children plays the closing
   animation. The playback options are the same as for opening. */
bool __stdcall unit_action_begin_closing(long unit_index, s_unit_request *request);

/* Requests a single animation, called an impulse, and returns true if it starts or its name
   matches the current base request. The base can play a different clip under that name.
   If the search finds the animation only in the default mode, the unit tries to switch to
   that mode. It requests the animation even if the switch fails.
   An unattached unit can also turn to the supplied heading. */
bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request);

/* Requests a melee animation and returns true if the unit accepts it.
   Actors and scripts attack this way. The animation's primary events can cause area damage.
   Rising and airborne attacks take precedence over the requested melee variant. */
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request);

/* Requests a player's melee attack and returns true if a strike, recovery or lunge becomes active.
   A recovery plays after a strike in a combination. A strike can damage its target on a set tick.
   A lunge leaves the blow to the following strike.
   The secondary event lets the next attack start before the current clip ends. The weapon,
   a charging or charged trigger, a grenade throw or a rough ride can block the attack. */
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request);

/* Advances the attack and returns true while it or a follow-up continues.
   The unit attempts the blow on the strike tick. The request can suppress damage to the target,
   as it does for a blow from another machine. A lunge can lead into the strike before the motion ends. */
bool __stdcall unit_action_melee_attack_update(long unit_index, long request_type);

/* Forgets the strike so that the next attack starts a new combination. */
void __stdcall unit_action_melee_attack_interrupted(long unit_index, long request_type);

/* Hides the rider according to the seat and its damage region, then asks the vehicle to close. */
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long request_type);

/* Keeps entry active and always returns true. The entry animation ends the request.
   For the first 0.2 seconds a biped also pushes down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long request_type);

/* Attaches the rider to a vehicle seat and returns true if entry succeeds.
   Forced entry can return false after attachment if the other occupant's ejection fails.
   While the entry animation runs, the rider asks the vehicle to pause its closing animation
   if the seat supports opening and closing. Only channels already playing can pause. */
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request);

/* Requests a dismount and returns true if the exit request becomes active.
   A rider already leaving, boarding or being ejected cannot start an exit.
   A vehicle acting as a rider detaches immediately but still gets an active exit request. */
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request);

/* Finishes a vehicle exit with the stored hurry setting and the motion from the animation. */
void __stdcall unit_action_complete_dismount(long unit_index, long request_type);

/* Leaves the vehicle without an animation and always returns true, even if the unit has already left. */
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request);

/* Keeps the exit active and always returns true. The exit animation ends the request.
   If another animation replaces it, the rider tries to start the exit again.
   For the first 0.2 seconds a biped also pushes down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long request_type);

/* Starts boarding from a boarding seat and returns true if the request becomes active.
   During the animation the unit requests ejection of the rider of another seat, the target.
   If the unit will take that seat and steer, it asks the seat to open and turns a local
   player's view to the vehicle's heading. */
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request);

/* Ends boarding by leaving the vehicle or requesting ejection of the target seat's occupant and trying to take
   that seat. A failed transfer leaves the rider outside. Without a target seat, the rider stays put. */
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long request_type);

/* Keeps boarding active and always returns true. The boarding animation ends the request.
   The unit requests ejection of the target seat's occupant from the primary event frame onward,
   or immediately if there is no such event. For the first 0.2 seconds a boarding biped also
   pushes down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_board_update(long unit_index, long request_type);

/* Requests ejection and returns true if the rider leaves at once or the ejection animation
   or its idle fallback starts. Immediate ejection keeps the stored death request.
   Animated ejection records a new one. */
bool __stdcall unit_action_vehicle_ejection(long unit_index, s_unit_request *request);

/* Ejects the rider with the stored death request and forces a hard landing for a biped. The two-second ban on
   vehicle entry applies to players except on distributed clients. */
void __stdcall unit_action_finish_forced_dismount(long unit_index, long request_type);

/* Returns true while an action overlay or the requested base animation has the ejection name.
   The name still counts if the base animation plays idle instead. Once the name disappears,
   ejects the rider and returns false. */
bool __stdcall unit_action_vehicle_ejection_update(long unit_index, long request_type);

/* Requests a vehicle flip and returns true if the target is an overturned vehicle.
   On success, it sets the axis and direction for vehicle_update_flip_recovery.
   The unit that flips the vehicle receives credit for damage it causes. */
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request);

/* Returns the biped's current physics mode, an e_biped_physics_mode. */
long __fastcall biped_get_physics_mode(long unit_index);

/* Starts a climb at the requested point and returns true if the unit enters climbing physics
   or starts the entry pose. An immediate climb drops all other actions. Otherwise the unit
   tries the entry animation and falls back to idle in the climbing mode. */
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request);

/* Starts the climb where the entry animation has left the unit. Corrects the root node so that the body does
   not move. */
void __stdcall unit_action_vertical_entry_finished(long unit_index, long request_type);

/* Requests an exit from a climb and returns true if the exit animation or its idle fallback
   starts and the request becomes active. The pose uses the requested point and facing.
   The end of _animation_exit_vertical finishes the request and selects the airborne animation. */
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request);

/* Requests cover and returns true if the entry animation or idle in the cover mode starts.
   A new cover pose uses the requested point and facing. From a peek, the pose that looks
   out of cover, the unit returns to the corresponding cover pose in place. */
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request);

/* Requests a peek from cover and returns true if the entry animation or idle in the peek mode starts.
   A new peek uses the requested point and facing. From a cover pose, the unit uses the
   corresponding peek pose in place. */
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request);

/* Requests a named pose at the current position and returns true if the entry animation
   or idle in that mode starts. Success detaches the unit from its parent. */
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request);

/* Leaves a pose with its exit animation and returns true only if that starts. Without the animation, leaves the
   pose at once and returns false. A unit already out of its pose also returns false. */
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request);

/* Returns the unit to its normal idle stance when a pose or movement animation ends. */
void __stdcall unit_action_pose_exit_finished(long unit_index, long request_type);

/* Requests flight after a pose and returns true if the exit animation starts.
   Flight begins when that animation ends. An immediate exit leaves flight unrequested. */
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request);

/* Restores the flying pose and flight physics of a biped. Other units return to idle. */
void __stdcall unit_action_resume_flight_finished(long unit_index, long request_type);

/* Schedules a blow ahead, to the left or to the right and returns true if the direction is valid.
   The blow is due at the primary event, or after 0.8 seconds if the clip has no event.
   If the animation cannot start, the unit tries to face its aim and schedules the blow
   for the second update. */
bool __stdcall unit_action_smash_obstacle(long unit_index, s_unit_request *request);

/* Counts down to the blow and returns true while a target is specified and the strike is still pending.
   On the strike tick, tries to damage the obstacle if it is still ahead. The blow points upward
   and in the requested direction. A biped can also play its impact effect. The attempt ends the action. */
bool __stdcall unit_action_smash_obstacle_update(long unit_index, long request_type);

/* Requests a vault at the given point and facing and returns true if the entry animation
   or idle in vault mode starts. */
bool __stdcall unit_action_vault_obstacle(long unit_index, s_unit_request *request);

/* Requests a climb onto an obstacle at the given point and facing and returns true if the
   entry animation or idle in climb mode starts. */
bool __stdcall unit_action_climb_onto_obstacle(long unit_index, s_unit_request *request);

/* Starts flight immediately or requests a takeoff pose and returns true if the requested animation
   or its fallback starts. Animated takeoff waits for the clip to end before starting flying physics.
   If the takeoff clip fails, the unit tries idle in flying mode. That fallback can succeed without
   starting flying physics. */
bool __stdcall unit_action_takeoff(long unit_index, s_unit_request *request);

/* Ends any landing in progress and switches the biped to flight. */
void __fastcall biped_set_flying_physics(long unit_index);

/* Goes into the flying mode, with flying physics, when the takeoff animation has ended. */
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long request_type);

/* Requests a landing at the given point and facing and returns true if the landing or its fallback succeeds.
   The pose first tries the landing animation and then idle in flying mode.
   If a biped is still without the landing animation, it tries idle in the default mode.
   Only success in the default mode clears its actions and restores walking physics on this path. */
bool __stdcall unit_action_land(long unit_index, s_unit_request *request);

/* Returns the unit to idle, and a biped to walking physics, when the landing animation has ended. */
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long request_type);

/* Requests one of four perch poses at the given point and facing and returns true if the entry
   animation or idle in the selected perch mode starts.
   A biped already moving under animation control skips the entry animation. */
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request);

/* Prepares a leap and returns true if the exit animation starts and the unit saves the target.
   The unit tries to leap when the animation ends. Without an exit animation, the unit leaves
   the pose but the function returns false. */
bool __stdcall unit_action_leap_from_pose(long unit_index, s_unit_request *request);

/* Tries to leap to the stored target at 0.01 above the minimum speed that reaches it.
   The first calculation aims straight and leaves the minimum speed unset if gravity is nonpositive
   or if both the horizontal distance and the target's height above the unit are at most 0.0001.
   This includes a target directly below the unit. */
void __stdcall unit_action_leap_on_exit(long unit_index, long request_type);

/* Plays the jump preparation animation and returns true if it starts.
   An unattached unit also turns if the request supplies a heading. Airborne bipeds skip preparation. */
bool __stdcall unit_action_prepare_jump(long unit_index, s_unit_request *request);

/* Makes a biped jump when the animation that prepares it has ended. */
void __stdcall unit_action_jump_preparation_finished(long unit_index, long request_type);

/* Holds a revived unit in its revival pose and returns true if it finds the required marker
   and starts the hold animation. A swarm creature can take over a unit. The caller revives
   that unit before requesting the pose. Variant 0 or 1 selects the marker and animation.
   The hold lasts for the requested ticks, or two seconds for a nonpositive tick count.
   A biped switches to walking physics even if the hold fails. */
bool __stdcall unit_action_revival_hold(long unit_index, s_unit_request *request);

/* Counts down the revival hold and returns true while the hold continues.
   When the timer expires, tries to play the release and returns false.
   Leaving both hold animations early ends the hold without a release. */
bool __stdcall unit_action_revival_hold_update(long unit_index, long request_type);

/* Requests that a vehicle let out a squad member and returns true if opening or the spawn animation
   succeeds. If the vehicle is closing, it requests opening first. The update then tries the spawn
   animation. Otherwise the vehicle requests the spawn animation at once. */
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request);

/* Advances the vehicle's spawn request and returns true while it waits for the opening or spawn event.
   A paused, frozen or finished opening counts as open. Failure to play the spawn animation ends the request.
   A zero-tick delay leaves it active while that animation remains current. Once it changes, the vehicle
   can try the spawn animation again. Only a positive countdown that reaches zero triggers a spawn
   attempt, and only if the vehicle's body is not depleted.
   Reaching zero ends the request either way. */
bool __stdcall unit_action_squad_spawn_update(long unit_index, long request_type);

/* Schedules the weapon check below and always returns true.
   The unit tries the flinch action in flinch mode first. If that fails, it tries default mode.
   The check falls on the animation event or one third of the way through the clip if it has
   no event. If both attempts fail, the check runs on the next update. */
bool __stdcall unit_action_start_flinch(long unit_index, s_unit_request *request);

/* Counts down to the weapon check and returns true while the check is pending.
   The unit keeps a melee weapon. For any other primary weapon, it tries to create a replacement
   from its actor's melee settings. It drops the original if there is no replacement or creation fails.
   The check ends even if the unit cannot take the new weapon. */
bool __stdcall unit_action_resolve_weapon_loss(long unit_index, long request_type);

/* Plays the melee flurry that actors use to taunt and returns true if the animation starts.
   Its primary event can damage nearby objects. Distributed clients leave the damage to the host. */
bool __stdcall unit_action_melee_flurry(long unit_index, s_unit_request *request);

/* Starts the animation that sets up the primary weapon and returns true if it starts.
   An unattached unit also turns if the request supplies a nonzero horizontal direction. */
bool __stdcall unit_action_plant_weapon(long unit_index, s_unit_request *request);

/* Waits for the deployment event and returns true while the wait continues.
   At the event, tries to set the weapon up and returns false even if the attempt fails.
   A different animation also ends the wait. */
bool __stdcall unit_action_plant_weapon_update(long unit_index, long request_type);

/* Tries to set the weapon up at the end of the animation if its event has not already tried. A failed attempt at
   the event prevents a second one. */
void __stdcall unit_action_plant_weapon_finished(long unit_index, long request_type);

/* Stands a unit upright and turns it to a horizontal direction, unless it is attached to another object. */
void __fastcall unit_action_set_horizontal_facing(long unit_index, point2f const *facing);

/* Plays the first-person weapon animation for the selected hand.
   For a local player with a unit, overheating and recovery also go to the unit as requests.
   Firing sets that hand's animation blend timer to 0.3 seconds, even if the shot fails. */
void __fastcall first_person_weapon_apply_state(long user_index, long state, long hand, long weapon_index);

#endif
