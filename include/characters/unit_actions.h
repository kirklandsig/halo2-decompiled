/* Declares handlers for weapon, vehicle and movement requests, animation callbacks and physics helpers.
   To find the handlers of a request, begin at g_unit_request_definition_table in unit_request_dispatch.cpp.
   A start handler takes an s_unit_request. An update handler takes the request type and returns bool.
   A handler that takes the type and returns nothing ends an action. The finished and interrupted fields
   select the handlers for normal completion and interruption.
   unit_request_dispatch selects a start handler by request type. The handler reports success.
   unit_action_advance_active_requests calls each request's update handler if the request is active
   when its turn comes and it has a handler.
   Returning true asks for another tick. Returning false clears the active bit without calling the finish handler.
   An animation can also finish a request.
   An animation has a mode, such as crouched or flying, and an action. Its primary event can mark a blow or release.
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

/* Handles an animation's end and can change the next mode and action. An overlay plays over the base animation.
   During seat entry, the base mode selects the request to finish even when an overlay ends. Otherwise the ending
   animation's name selects it. Overlays pass NULL for both names. A second-barrel shot can also request overheating. */
void __fastcall unit_action_on_animation_end(long unit_index, long animation_name, long *mode_name, long *action_name);

/* Tries to restore default idle and clears the pose and active requests without calling their handlers.
   A biped uses the idle animation's starting transform, if available, to adjust its heading. */
void __fastcall unit_action_reset(long unit_index);

/* Returns true if the overlay or base animation exists in the current mode or a fallback.
   Without a current mode the search starts in default mode. _animation_mode_after_script is a mode
   in which scripts can leave a unit. From that mode, passing use_default_mode allows a retry in
   default mode. Only a successful retry sets it true. */
bool __fastcall unit_action_has_animation(long unit_index, bool *use_default_mode, long animation_name);

/* Returns the unit's current pose mode. */
s_unit_pose_mode __fastcall unit_action_get_pose_mode(long unit_index);

/* Requests a reload in either hand and returns true if the selected magazine starts reloading.
   The current action, a grenade throw or a rough ride can block it. A rough ride exceeds
   the seat's or unseated unit's positive action_limit on any scaled local acceleration axis.
   A multistage reload starts with its own animation instead of the unit's. */
bool __stdcall unit_action_weapon_reload(long unit_index, s_unit_request *request);

/* Returns true while the selected magazine is busy reloading or chambering a round.
   This includes pauses between reload stages and the wait before chambering. */
bool __stdcall unit_action_weapon_reload_update(long unit_index, long request_type);

/* Stops all reloads in that hand. A single-stage reload past halfway to its load event still adds rounds.
   The same test passes if both load timers are NONE. */
void __stdcall unit_action_weapon_reload_interrupted(long unit_index, long request_type);

/* Requests a firing, chambering, charging, overheating or recovery animation. Returns true if it starts
   or matches the base request by name, even if the clip differs. The request selects the hand and any barrel,
   magazine or trigger. Both hands try the default overlay for firing without blending it in.
   Other offhand requests try the second overlay. If the overlay fails, the base animation can still blend. */
bool __stdcall unit_action_play_weapon_animation(long unit_index, s_unit_request *request);

/* Requests a grenade throw and returns true only if a timed throw starts. The biped asks to drop its offhand weapon.
   The primary weapon can block the throw. A boarding seat needs a grenade marker. An immediate throw supplies
   an origin and direction but returns false even on release. Actors calculate launch velocity. Local clients send eye position and aim. */
bool __stdcall unit_grenade_begin_throw(long unit_index, s_unit_request *request);

/* Advances the throw and returns true while the grenade or its animation needs another tick.
   Tries to create the grenade on tick two and release it on the first later tick at or
   past the saved primary event time, or tick three without one. The timer runs even when
   the animation pauses. Release can discard the grenade.
   After release or failed creation, either throw name on an action overlay or the base
   request keeps the throw active, even when paused. */
bool __stdcall unit_action_throw_grenade_update(long unit_index, long request_type);

/* Releases or discards any grenade in hand and resets the interrupted throw to idle. */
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

/* Drops the selected hand's weapon and returns true if that hand held one.
   An identical weapon in the other hand takes spare rounds first, then loaded rounds until
   its reserve is full. It keeps the better charge. A drop can delete the weapon.
   Only a primary drop can select a replacement. */
bool __stdcall unit_action_drop_weapon(long unit_index, s_unit_request *request);

/* Tries to pick up an unheld weapon in the requested hand and returns true if the unit takes it, even if it stays
   stowed. Both best-weapon modes need an empty primary hand and may select another weapon. A failed pickup can still
   drop a weapon. */
bool __stdcall unit_action_pickup_weapon(long unit_index, s_unit_request *request);

/* Offers the unit's primary weapon to a player and returns true if the player takes it.
   The trade succeeds even if the unit cannot take the player's weapon in exchange.
   On refusal, the unit tries to put the offered weapon back in hand. */
bool __stdcall unit_action_trade_weapons(long unit_index, s_unit_request *request);

/* Requests opening on a vehicle or newly deployed weapon and recursively on units attached by model variants.
   Returns true if any accepts, including a base request with the same name but a different clip. Opening and closing
   can finish matching requests on the unit and its direct children or pause playing channels on the original unit alone. */
bool __stdcall unit_action_begin_opening(long unit_index, s_unit_request *request);

/* Requests closing and returns true if any unit accepts it.
   The search, name matching and playback options are the same as for opening. */
bool __stdcall unit_action_begin_closing(long unit_index, s_unit_request *request);

/* Requests a single animation, called an impulse. Returns true if the search finds it
   and it starts or already matches the base request by name, even if the clip differs.
   A match only in default mode prompts a switch, but a failed switch still allows playback.
   An unattached unit can turn to the supplied heading. */
bool __stdcall unit_action_play_impulse(long unit_index, s_unit_request *request);

/* Requests a melee animation and returns true if the unit accepts it.
   Actors and scripts attack this way. The animation's primary events can cause area damage.
   Rising and airborne attacks take precedence over the requested melee variant. */
bool __stdcall unit_action_melee(long unit_index, s_unit_request *request);

/* Requests a player's melee attack and returns true if a strike, recovery or lunge starts. A recovery follows a strike
   in a combination. A lunge leaves damage to the next strike's set tick. The secondary event allows an early follow-up.
   The primary weapon, a charging or charged primary trigger, a grenade throw or a rough ride can block the attack. */
bool __stdcall unit_action_melee_attack(long unit_index, s_unit_request *request);

/* Advances the attack and returns true while it or a follow-up continues.
   The unit attempts the blow on the strike tick. The request can suppress damage to the target,
   as it does for a blow from another machine. A lunge can lead into the strike before the motion ends. */
bool __stdcall unit_action_melee_attack_update(long unit_index, long request_type);

/* Forgets the strike so that the next attack starts a new combination. */
void __stdcall unit_action_melee_attack_interrupted(long unit_index, long request_type);

/* Sets the seated rider's visibility according to the seat and its damage region,
   then requests closing if the seat supports it. */
void __stdcall unit_action_finalize_seat_occupancy(long unit_index, long request_type);

/* Keeps entry active and always returns true. Even an overlay ending during seat entry can finish the request.
   For the first 0.2 seconds a biped can push down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_entry_update(long unit_index, long request_type);

/* Attaches the rider to a vehicle seat and returns true if entry succeeds.
   Forced entry can return false after attachment if ejection fails.
   A rider that has no entry animation or skips it finishes at once. Otherwise the rider
   requests closing if the seat supports it. If the request succeeds, the vehicle pauses
   its playing transition, base and slow movement channels. */
bool __stdcall unit_action_vehicle_entry(long unit_index, s_unit_request *request);

/* Requests a dismount and returns true if the exit request becomes active.
   A rider already leaving, boarding or being ejected cannot start an exit.
   A vehicle acting as a rider detaches immediately but still gets an active exit request. */
bool __stdcall unit_action_vehicle_exit(long unit_index, s_unit_request *request);

/* Finishes a vehicle exit with the stored hurry setting and the motion from the animation. */
void __stdcall unit_action_complete_dismount(long unit_index, long request_type);

/* Leaves the vehicle at once and always returns true, even if already out.
   A nonvehicle rider can switch to the airborne animation. */
bool __stdcall unit_action_vehicle_exit_immediate(long unit_index, s_unit_request *request);

/* Keeps the exit active and always returns true. The exit animation ends the request.
   The rider retries the dismount if the base request changes names. An idle clip under the exit name still counts.
   For the first 0.2 seconds a biped can push down on a vehicle attached to another object. */
bool __stdcall unit_action_vehicle_exit_update(long unit_index, long request_type);

/* Starts boarding from a boarding seat and returns true if the request becomes active.
   The unit can ask to eject the target seat's occupant. To take that seat and steer,
   it requests opening if supported and turns a local player's view to the vehicle's intended heading. */
bool __stdcall unit_action_vehicle_board(long unit_index, s_unit_request *request);

/* Ends boarding by leaving the vehicle or requesting ejection of the target seat's occupant and trying to take
   that seat. A failed transfer leaves the rider outside. Without a target seat, the rider stays put. */
void __stdcall unit_action_complete_boarding_transfer(long unit_index, long request_type);

/* Keeps boarding active until the animation ends and always returns true.
   Tries to eject the target seat's occupant from the base clip's primary event onward,
   or immediately without the clip or event. For the first 0.2 seconds a biped can
   push down on a vehicle attached to another object. */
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
   The vehicle takes its damage credit from the flipper's damage owner.
   The request can also specify NONE for the flipper. */
bool __stdcall unit_action_vehicle_flip(long unit_index, s_unit_request *request);

/* Returns the biped's current physics mode, an e_biped_physics_mode. */
long __fastcall biped_get_physics_mode(long unit_index);

/* Starts a climb at the requested point and returns true if the unit enters climbing physics
   or starts the entry pose. An immediate climb drops all other actions. Otherwise the unit
   tries the entry animation and falls back to idle in the climbing mode. */
bool __stdcall unit_action_enter_vertical_movement(long unit_index, s_unit_request *request);

/* Starts the climb where entry ends and corrects the root so the body stays in place.
   Both steps require the starting transform of the climbing idle animation. */
void __stdcall unit_action_vertical_entry_finished(long unit_index, long request_type);

/* Requests an exit from a climb and returns true if the exit animation or its idle fallback
   starts and the request becomes active. The pose uses the requested point and facing.
   The end of _animation_exit_vertical finishes the request and selects the airborne animation. */
bool __stdcall unit_action_exit_vertical_movement(long unit_index, s_unit_request *request);

/* Requests cover and returns true if the entry animation or idle in cover mode starts.
   A new pose uses the requested point and facing. When looking out of cover or using _cover_from_pose,
   the unit needs a peek animation mode and returns to the matching cover pose in place. */
bool __stdcall unit_action_take_cover(long unit_index, s_unit_request *request);

/* Requests a peek from cover and returns true if the entry animation or idle in peek mode starts.
   A new peek uses the requested point and facing. In a cover pose or with _cover_from_pose,
   the unit needs a cover animation mode and takes the matching peek pose in place. */
bool __stdcall unit_action_peek_from_cover(long unit_index, s_unit_request *request);

/* Requests a named pose at the current position and returns true if the entry animation
   or idle in that mode starts. Success detaches the unit from its parent. */
bool __stdcall unit_action_play_named_pose(long unit_index, s_unit_request *request);

/* Leaves a pose and returns true only if the exit animation starts. If it fails, the unit leaves the pose
   at once, restores physics and tries default idle. A unit already out of its pose returns false. */
bool __stdcall unit_action_exit_pose(long unit_index, s_unit_request *request);

/* Clears the pose and tries to return the unit to idle when a pose or movement animation ends.
   The airborne animation can follow, except after a climb onto an obstacle. */
void __stdcall unit_action_pose_exit_finished(long unit_index, long request_type);

/* Requests flight after a pose and returns true if the exit animation starts.
   When it ends, flight takes precedence over a leap. Only bipeds switch to flying physics.
   An immediate exit skips the flight request. */
bool __stdcall unit_action_resume_flight(long unit_index, s_unit_request *request);

/* Clears the pose mode and switches a biped to flying physics even if flying idle fails.
   Other units try to return to default idle. */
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

/* Switches to flying physics after takeoff even if flying idle fails. Requires a biped. */
void __stdcall unit_action_enable_hover_after_takeoff(long unit_index, long request_type);

/* Requests landing at the given point and facing and returns the last attempt's result.
   Tries landing, then idle in flying mode. On failure or a base name other than landing,
   a biped tries default idle even after a successful flying idle. Only success in
   default idle clears its actions and restores walking physics here. */
bool __stdcall unit_action_land(long unit_index, s_unit_request *request);

/* Tries to restore default idle when landing ends.
   A biped switches to walking physics even if the idle animation fails. */
void __stdcall unit_action_restore_walking_after_flight(long unit_index, long request_type);

/* Requests one of four perch poses at the given point and facing and returns true if the entry
   animation or idle in the selected perch mode starts.
   A biped already moving under animation control skips the entry animation. */
bool __stdcall unit_action_set_perch_pose(long unit_index, s_unit_request *request);

/* Prepares a leap and returns true if the exit animation starts and the unit saves the target.
   When the animation ends, the unit tries to leap unless it has a flight request.
   Without an exit animation, the unit leaves the pose and returns false. */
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

/* Holds a revived unit in its pose and returns true if it finds the marker and starts the hold.
   Revive the unit first. Variant 0 or 1 selects the marker and animation.
   The hold lasts up to the requested ticks, or two seconds for a nonpositive count.
   A biped switches to walking physics even on failure. An attached unit leaves the new
   root frame's forward and up vectors unset. */
bool __stdcall unit_action_revival_hold(long unit_index, s_unit_request *request);

/* Counts down the revival hold and returns true while the hold continues.
   When the timer expires, tries to play the release and returns false.
   Leaving both hold animations early ends the hold without a release. */
bool __stdcall unit_action_revival_hold_update(long unit_index, long request_type);

/* Requests that a vehicle let out a squad member and returns true if the first animation request succeeds.
   A closing vehicle first requests opening on itself and its variant children. If any accepts, the update
   tries the spawn animation. A vehicle that is not closing requests the spawn animation at once. */
bool __stdcall unit_action_begin_squad_spawn(long unit_index, s_unit_request *request);

/* Advances the spawn request and returns true while it needs another tick.
   A paused, frozen or finished opening counts as open. Failure to start spawning ends the request.
   The delay runs to the primary event, or three seconds without one. Once opening stops blocking the request,
   a zero-tick delay allows a retry if the base name is not squad spawn. A positive countdown can outlast the clip.
   Reaching zero ends the request and attempts a spawn unless the vehicle's body is depleted. */
bool __stdcall unit_action_squad_spawn_update(long unit_index, long request_type);

/* Schedules a check for weapon loss and always returns true. The unit tries the flinch animation
   in flinch mode, then in default mode. The check falls at the primary event or one third of the way
   through the clip if it has no event. If both attempts fail, the check runs on the next update. */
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

/* Waits for the weapon deployment animation's primary event and returns true while waiting.
   At or past the event, tries to set up the weapon and returns false even on failure.
   A change of base request name ends the wait. Without an event, the finish handler can try deployment. */
bool __stdcall unit_action_plant_weapon_update(long unit_index, long request_type);

/* Tries to set the weapon up at the end of the animation if its event has not already tried. A failed attempt at
   the event prevents a second one. */
void __stdcall unit_action_plant_weapon_finished(long unit_index, long request_type);

/* Stands a unit upright and turns it to a horizontal direction, unless it is attached to another object. */
void __fastcall unit_action_set_horizontal_facing(long unit_index, point2f const *facing);

/* Requests the hand's first-person weapon animation unless user_index is NONE.
   For a local player with a unit, overheating and recovery also go to the unit.
   Firing then sets the hand's blend timer to 0.3 seconds even if the shot fails. */
void __fastcall first_person_weapon_apply_state(long user_index, long state, long hand, long weapon_index);

#endif
