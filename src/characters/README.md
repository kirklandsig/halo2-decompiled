# Characters: the bodies of players and the AI

A *biped* is a character on legs, such as the one that a player controls. Some bipeds fly.
Bipeds and [vehicles](../vehicles/README.md) are both *units*: they share controls, seats, weapons in hand and animation code.
*Creatures* are small and have controls of their own. A swarm or a flock can steer them, and they move by the same physics as
bipeds. An *actor* is the AI that controls a unit, and a *tick* is one step of the simulation.

## How it works

1. **Controls.** Players, actors and recorded movements all fill an `s_unit_control_input` with movement, buttons and
   directions. [`unit_apply_control_state`](unit_object_type.cpp) copies it into the unit.
   [`unit_update_control_input`](unit_object_type.cpp) passes the driver's facing, throttle and selected buttons
   to the [vehicle](../vehicles/README.md#how-it-works). The seat animation helps decide when control changes hands.
2. **Before physics.** [`unit_on_update`](unit_object_type.cpp) passes the triggers to the weapons and turns the aim.
   [`biped_tick_movement_and_animation`](bipeds.cpp) turns the body, and
   [`character_physics_compute_move`](character_physics_move.cpp) computes its velocity. The physics mode decides how:
   walking, flying, fallen, lunging at a melee target or following an animation.
3. **Actions.** [`unit_request_dispatch`](unit_request_dispatch.cpp) starts actions such as reloading, throwing a grenade or entering a seat.
   Its table lists up to four handlers for each action: start, update, finish and interrupt.
   Most are in [unit_actions.cpp](unit_actions.cpp). [`unit_action_advance_active_requests`](unit_request_ticks.cpp) runs the updates
   before the animations advance. Often the end of an animation finishes the action.
4. **Animation.** [`unit_animation_advance_channels`](unit_animation_control.cpp) plays the base animation and the layers over it.
5. **After physics.** [`biped_late_update`](bipeds.cpp) handles crouching, jumping and contact with the ground.
6. **Death.** [`biped_on_death`](bipeds.cpp) switches to the fallen mode, in which the body usually slides as one sphere.
   [`biped_update_ragdoll`](bipeds.cpp) can then turn it into a *ragdoll*, bodies linked by joints.

### How does a player's jump work?

1. **The button.** [Players](../players/README.md#how-does-a-players-jump-work) shows how it reaches the unit as `_input_jump_bit`.
2. **May it jump?** [`biped_update_jump_control`](bipeds.cpp) runs in `biped_late_update`. The biped must not count as airborne,
   its last takeoff must be more than 0.16 seconds ago, and it must not be recovering from a hard landing.
   The game allows up to 0.3 seconds, rounded to ticks, for a held press to take effect. A player can press a little before landing
   and hold until takeoff. Each jump needs a new press.
3. **Takeoff.** [`biped_apply_takeoff_velocity`](bipeds.cpp) measures speed along the biped's up axis relative to the platform
   underfoot. The target speed starts at `jump_velocity` in the biped's definition. If the biped falls short of the target,
   the function makes up the difference.
   Stun lowers the target speed for a player. [`biped_mark_airborne`](biped_airborne_and_motion.cpp) makes the biped count as airborne at once.
4. **In the air.** From the next tick on,
   [`character_physics_compute_walking_velocity`](character_physics_walking.cpp) takes gravity off the vertical speed and limits
   how fast the stick can change the horizontal one. [`biped_manage_fall_and_tumble`](bipeds.cpp) requests the animation.
   Outside multiplayer, [`biped_check_fatal_descent`](bipeds.cpp) can kill a walker that falls too fast unless it is immune to falls
   or invulnerable. Distributed clients skip this check.
   [Falling out of the level](../players/README.md#how-it-works) has a separate timer.
5. **Landing.** The search for ground pauses for 0.16 seconds after takeoff. Then
   [`character_physics_update_ground_contact`](character_physics_walking.cpp) reports the touchdown and its speed.
   [`biped_begin_landing_recovery`](bipeds.cpp) compares the impact speed with the soft and hard landing thresholds in the
   biped's definition. Below the soft threshold an ordinary jump needs no recovery. During hard landing recovery the biped cannot walk.

A biped that walks off an edge counts as airborne only after a delay of 0.18 seconds rounded to whole ticks
([`biped_is_airborne`](biped_airborne.cpp), [biped_airborne.h](../../include/characters/biped_airborne.h)).
Until then it can still jump.

## Where to start

- [bipeds.cpp](bipeds.cpp) follows a biped from steering to jumps, landings and death.
- [unit_object_type.cpp](unit_object_type.cpp) shows what bipeds and vehicles share. Its first comment lists the functions by subject.
  For [a melee hit from behind](../../docs/notes/damage_and_shields.md#a-melee-hit-from-behind), follow
  `unit_strike_melee` to `unit_apply_melee_damage`.
- [unit_request_dispatch.cpp](unit_request_dispatch.cpp) lists every action with its handlers.
- [unit_animation_control.cpp](unit_animation_control.cpp) shows how aim, weapons and hits change the pose.
- [creature_object_type.cpp](creature_object_type.cpp) shows a small creature's tick. [ai/swarms](../ai/swarms/README.md) steers it.
- [scenario_unit_playback.cpp](scenario_unit_playback.cpp) shows how a recording takes over a unit.

Notes: [walking and jumping of the AI](../../docs/notes/walking.md), [unit actions](../../docs/notes/actions.md),
[aim and gaze](../../docs/notes/gaze.md), [footsteps](../../docs/notes/footsteps.md),
[recorded animation](../../docs/notes/recorded_animation.md).

## The files

### Character movement: walking, flying and support

| File | What it holds |
| --- | --- |
| [character_physics_move.cpp](character_physics_move.cpp) [.h](../../include/characters/character_physics_move.h) | Computes character velocity and orientation and checks for room to stand |
| [character_physics_walking.cpp](character_physics_walking.cpp) [.h](../../include/characters/character_physics_walking.h) | Finds walkable ground and moves characters across slopes, platforms and conveyors |
| [character_physics_flight.cpp](character_physics_flight.cpp) [.h](../../include/characters/character_physics_flight.h) | Computes speed, turning, banking and the movement animation of a flying character |
| [character_motion_and_contacts.cpp](character_motion_and_contacts.cpp) [.h](../../include/characters/character_motion_and_contacts.h) | Switches physics modes, prepares the input for the next move and updates support |
| [character_animation_tracking.cpp](character_animation_tracking.cpp) [.h](../../include/characters/character_animation_tracking.h) | Moves a character along with its animation and checks how far its body strays |

### Bipeds and creatures: jumps, falls and death

| File | What it holds |
| --- | --- |
| [bipeds.cpp](bipeds.cpp) [.h](../../include/characters/bipeds.h) | Updates walking, flight, jumps, landings, lunges, animation and jointed bodies after death |
| [biped_airborne.cpp](biped_airborne.cpp) [.h](../../include/characters/biped_airborne.h) | Tests whether a biped has been off the ground long enough to count as airborne |
| [biped_airborne_and_motion.cpp](biped_airborne_and_motion.cpp) [.h](../../include/characters/biped_airborne_and_motion.h) | Marks a biped airborne and applies or defers position corrections from animation |
| [biped_airborne_walker.cpp](biped_airborne_walker.cpp) [.h](../../include/characters/biped_airborne_walker.h) | Checks whether a walking biped is airborne to keep its body awake |
| [biped_platform_contact.cpp](biped_platform_contact.cpp) [.h](../../include/characters/biped_platform_contact.h) | Tells whether a biped still stands on another object or was just carried by a platform |
| [biped_lunge_and_ragdoll.cpp](biped_lunge_and_ragdoll.cpp) [.h](../../include/characters/biped_lunge_and_ragdoll.h) | Computes the rush at a melee target and how a fallen body slides and settles |
| [biped_death_physics.cpp](biped_death_physics.cpp) [.h](../../include/characters/biped_death_physics.h) | Switches to fallen body motion and clears contact counters again if airborne |
| [biped_physics_reset.cpp](biped_physics_reset.cpp) [.h](../../include/characters/biped_physics_reset.h) | Restores walking, flying or fallen body motion and returns revived bipeds to physics |
| [biped_death_spawn.cpp](biped_death_spawn.cpp) | Spawns the characters named in a biped's definition where it dies |
| [biped_object_callbacks.cpp](biped_object_callbacks.cpp) [.h](../../include/characters/biped_object_callbacks.h) | Adjusts placement and posture, reports flight and stun, and forgets removed lunge targets |
| [creature_object_type.cpp](creature_object_type.cpp) [.h](../../include/characters/creature_object_type.h) | Creates creatures, steers them, chooses animations and attacks enemies in their path |

### Units and their controls

| File | What it holds |
| --- | --- |
| [unit_object_type.cpp](unit_object_type.cpp) [.h](../../include/characters/unit_object_type.h) | Creates and updates units, their controls, weapons, seats and damage reactions |
| [units.cpp](units.cpp) [.h](../../include/characters/units.h) | Lists seats, checks rider compatibility, finds occupants and sets unit activity |
| [unit_accessors.cpp](unit_accessors.cpp) [.h](../../include/characters/unit_accessors.h) | Visits a unit's riders and reads or changes single values such as aim, ammunition and boost |
| [unit_facing_axes.cpp](unit_facing_axes.cpp) [.h](../../include/characters/unit_facing_axes.h) | Uses aim to face along, against or across the direction of travel |
| [unit_turn_motion.cpp](unit_turn_motion.cpp) | Advances aim through acceleration, steady turning and braking |
| [unit_aim_directions.h](../../include/characters/unit_aim_directions.h) | Turns a clamped yaw and pitch back into an aim or look direction, in the PC version |
| [unit_eye_position.cpp](unit_eye_position.cpp) [.h](../../include/characters/unit_eye_position.h) | Finds a unit's viewpoint, and an object's center of mass |
| [unit_active_camouflage.cpp](unit_active_camouflage.cpp) [.h](../../include/characters/unit_active_camouflage.h) | Starts to fade out a unit's camouflage and flags the change for network updates |

### Actions and seats

| File | What it holds |
| --- | --- |
| [unit_request_dispatch.cpp](unit_request_dispatch.cpp) [.h](../../include/characters/unit_request_dispatch.h) | Dispatches requests and records their results for local player hints |
| [unit_actions.cpp](unit_actions.cpp) [.h](../../include/characters/unit_actions.h) | Coordinates weapon use, melee, boarding, climbing and flight with animations |
| [unit_request_ticks.cpp](unit_request_ticks.cpp) [.h](../../include/characters/unit_request_ticks.h) | Calls active update handlers and clears action bits when they return false |
| [unit_request_by_type.cpp](unit_request_by_type.cpp) | Requests an action with all its arguments set to zero |
| [unit_action_status.cpp](unit_action_status.cpp) [.h](../../include/characters/unit_action_status.h) | Checks whether a unit still has a particular action under way |
| [unit_seat_entry_animation.cpp](unit_seat_entry_animation.cpp) [.h](../../include/characters/unit_seat_entry_animation.h) | Lists five entry animations and tests whether a unit is playing one |
| [unit_seat_filters.cpp](unit_seat_filters.cpp) [.h](../../include/characters/unit_seat_filters.h) | Finds vehicle seats for squads and scripts, including seats on attached units |

### Weapons in hand

| File | What it holds |
| --- | --- |
| [unit_weapon_queries.cpp](unit_weapon_queries.cpp) [.h](../../include/characters/unit_weapon_queries.h) | Finds weapons by slot and checks whether a hand awaits overheat recovery |
| [unit_firing_weapon.cpp](unit_firing_weapon.cpp) | Looks for a gunner's mounted weapon, then the weapon in the primary hand |
| [unit_dual_wielding.cpp](unit_dual_wielding.cpp) [.h](../../include/characters/unit_dual_wielding.h) | Checks whether both hands hold weapons, excluding stowed weapons |
| [unit_grenade_state.cpp](unit_grenade_state.cpp) [.h](../../include/characters/unit_grenade_state.h) | Reports whether a throw is idle, starting, in hand or released |
| [unit_weapon_zoom.cpp](unit_weapon_zoom.cpp) [.h](../../include/characters/unit_weapon_zoom.h) | Cancels zoom in unit and player controls and chooses the zoom exit sound |
| [unit_hit.h](../../include/characters/unit_hit.h) | A melee hit's target, breakable face, material and damage scale |
| [aim_origin_modes.h](../../include/characters/aim_origin_modes.h) | Ways to ask where a unit would aim from at another place, such as standing or crouching |

### Animation choices and poses

| File | What it holds |
| --- | --- |
| [unit_animation_control.cpp](unit_animation_control.cpp) [.h](../../include/characters/unit_animation_control.h) | Chooses animations each tick, adds aim, flinches and gaze to the pose and starts speech |
| [unit_animation_access.cpp](unit_animation_access.cpp) [.h](../../include/characters/unit_animation_access.h) | Finds animations for a stance and weapon and checks playback and event times |
| [unit_animation_blend.cpp](unit_animation_blend.cpp) | Selects a pose by name or fades out all named poses |
| [biped_footstep_events.cpp](biped_footstep_events.cpp) [.h](../../include/characters/biped_footstep_events.h) | Chooses footstep effects from marked frames, speed and the slow movement blend |

### Recorded animation

| File | What it holds |
| --- | --- |
| [scenario_unit_playback.cpp](scenario_unit_playback.cpp) [.h](../../include/characters/scenario_unit_playback.h) | Manages the single playback slot, applies recorded controls and handles cleanup |
| [unit_recording_playback.h](../../include/characters/unit_recording_playback.h) | Playback state and calls for starting and checking recorded unit movements |
| [recorded_animation_lookup.cpp](recorded_animation_lookup.cpp) [.h](../../include/characters/recorded_animation_lookup.h) | Finds the first scenario recording with a matching name, ignoring case |
| [recorded_animation_version_layouts.cpp](recorded_animation_version_layouts.cpp) [.h](../../include/characters/recorded_animation_version_layouts.h) | Reads the initial controls according to the recording's control layout version |
| [recorded_animation_event_decoder.cpp](recorded_animation_event_decoder.cpp) | Decodes timed control changes and turns in version 4 recordings |
| [recorded_animation_control_fields.cpp](recorded_animation_control_fields.cpp) [.h](../../include/characters/recorded_animation_control_fields.h) | Applies version 4 changes to stance, aiming mode, movement, weapons and buttons |
| [recorded_animation_legacy_decoder.cpp](recorded_animation_legacy_decoder.cpp) | Decodes timed control changes in recording versions 1 through 3 |
| [recorded_animation_legacy_fields.cpp](recorded_animation_legacy_fields.cpp) [.h](../../include/characters/recorded_animation_legacy_fields.h) | Reads movement, stance, weapon choices and directions from older recordings |

### Records and declarations

| File | What it holds |
| --- | --- |
| [unit_record.h](../../include/characters/unit_record.h) | Biped and vehicle records for controls, movement, inventory, riders and damage history |
| [creature_datum.h](../../include/characters/creature_datum.h) | Creature controls, animation, movement, ground contact and damage timers |
| [unit_control_input.h](../../include/characters/unit_control_input.h) | Movement, stance, weapon selection, firing and aim commands for one tick |
| [unit_aim_target.h](../../include/characters/unit_aim_target.h) | Target object, model marker, player and aim assistance strengths |
| [unit_motion.h](../../include/characters/unit_motion.h) | Turn plans and calls for advancing aim in yaw and pitch |
| [unit_requests.h](../../include/characters/unit_requests.h) | Action requests, their arguments and calls for submitting them |
| [unit_weapon_set.h](../../include/characters/unit_weapon_set.h) | Both hand slots and their inventory version packed into four bytes |
| [unit_weapon_views.h](../../include/characters/unit_weapon_views.h) | Records and calls for finding held, stowed and mounted weapons |
| [character_physics_records.h](../../include/characters/character_physics_records.h) | Character movement inputs, supporting objects, ground contacts and each tick's motion |
| [character_motion_input.h](../../include/characters/character_motion_input.h) | Names the animation, fallen body and lunge fields within the movement input |
