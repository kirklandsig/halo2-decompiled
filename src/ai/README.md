# Artificial intelligence: what characters notice, decide and do

An *actor* makes decisions. It controls a *unit* (a character's body or a vehicle) or leads a swarm of creatures.
Nearby actors on one team form a clump and share knowledge.
A prop is the clump's record of an object or swarm. Each actor's reference to the prop records
how much that actor has noticed.

## How it works

1. **The tick.** [`game_loop_tick_update`](../main/game_loop.cpp) calls [`ai_run_tick`](ai_tick.cpp) in each running tick,
   one step of game time. When the AI is active and enabled, it updates squads, clumps, actors, lines of speech and flocks
   in this order. A distributed client skips these updates.
   In multiplayer the AI stays off. A distributed client gets the actors' controls from the host.
2. **An actor's life.** [`actor_create_from_placement`](actor_lifecycle.cpp) creates a unit with its weapons, or a
   swarm, at a starting location of a squad. [`actor_create`](ai.cpp) makes the actor and starts its root behavior. When
   the unit dies, [`unit_on_death`](../characters/unit_object_type.cpp) handles the weapons it carries.
   [`actor_remove_and_adjust_drops`](actor_lifecycle.cpp) can change ammunition, grenades and the delay before
   the weapons drop. It then frees the actor.
3. **One turn.** [`actor_update_all`](actor_lifecycle.cpp) records the positions and motion of all actors due to act
   before any of them decides. Follow [`actor_run_behavior_tick`](actor_lifecycle.cpp) for one actor's turn.
4. **Senses and memory.** [`actor_update_all`](actor_lifecycle.cpp) gives up to five actors per tick a chance to
   [check sight and hearing](#how-does-an-enemy-spot-you), each for one prop. A report from the clump can skip
   the wait for first notice. After losing sight, the actor can still [remember the prop](../../docs/notes/actor_memory.md). Shots,
   explosions and messages come through [`ai_event_dispatch`](ai_event_dispatch.cpp).
5. **Threats.** [`actor_assess_combat_situation`](actor_threat_assessment.cpp) finds the greatest threat. It chooses the
   target by a separate score, so the two can differ.
   [`actor_update_threat_and_friendly_fire`](actor_threat_assessment.cpp) turns the threat into a pressure,
   `smoothed_threat`, which rises fast and falls slowly. Triggers for cover and retreat read it.
6. **The decision.** [`actor_behavior_run_decision_step`](behaviors/actor_behavior_choice.cpp) walks a
   [tree of behaviors](behaviors/README.md#how-it-works). Each group keeps a child or chooses another until
   the actor reaches an action. For example, high pressure, low health and low shields can lead a fighter to
   [take cover](behaviors/README.md#how-an-enemy-decides-to-take-cover).
   [`actor_behavior_current_tick`](behaviors/actor_behavior.cpp) runs the action if it has a tick function.
   `actor_behavior_current_update_controls` lets the action ask the unit to aim or fire.
   For a swarm, [`swarm_update`](swarms/swarm_update.cpp) steers the creatures. The next step is for units.
7. **Aim and fire.** After the steering, [`actor_update_looking`](actor_aim_and_gaze.cpp) turns these wishes into
   directions for body, weapon and eyes. [`actor_update_weapon_fire`](actor_firing_update.cpp) checks `allow_fire` for a burst
   and gives a planned grenade priority. [`actor_apply_unit_controls`](actor_lifecycle.cpp) hands the result to the unit
   unless a player has control and player input is enabled.

### How does an enemy spot you?

1. [`prop_ref_update_awareness`](prop_tracking_and_hazards.cpp) calls [`ai_rate_line_of_sight`](ai_visibility_probes.cpp).
   For a hostile player, a blocked center line rules out sight. If it is clear, the game checks from either
   side of you and below you. One blocked line makes the view partial.
2. [`prop_rate_visibility`](actor_props.cpp) gives a blind actor no sight. It also hides an enemy player whose
   `camouflage_strength` exceeds 0.05. [`actor_rate_visual_detection`](actor_threat_assessment.cpp) checks range
   and usually the direction the actor looks. `actor_interpolate_sight_ranges` gives two ranges at that
   angle. Inside the longer range the actor can catch a glimpse. A partial view can give no more than that.
   With a clear line inside the shorter range, detection is clear, or high at less than six units.
3. The strongest of sight, sound and recent events sets `detection_level`. For a prop the actor has already perceived,
   a faint detection becomes clear. For an unnoticed enemy on foot,
   [`actor_get_prop_notice_increment`](actor_threat_assessment.cpp) uses that level and the actor's alertness
   to set the gain per tick. A faint glimpse alone adds nothing at the lowest alert tier.
   With no detection, [`actor_refresh_sight_and_memory`](prop_tracking_and_hazards.cpp)
   resets `notice_progress`. When progress reaches 1, it calls [`actor_notice_prop`](actor_props.cpp).
   Sound alone can leave the actor with a remembered position.

### The subfolders

- [behaviors](behaviors/README.md) holds what an actor can do, from fighting to righting a vehicle, and how it chooses.
- [fighting_places](fighting_places/README.md) finds the place to fight, hide or search from.
- [movement](movement/README.md) finds the way there and steers the actor on foot, in the air or at the wheel.
- [squads](squads/README.md) spawns actors in squads, gives them orders and runs the scripts that direct them.
- [speech](speech/README.md) decides who says which line, and when.
- [swarms](swarms/README.md) moves small creatures, in swarms led by an actor and in flocks that steer themselves.

## Where to start

- [actor_lifecycle.cpp](actor_lifecycle.cpp) shows an actor from its first weapon to its death. Begin with
  `actor_run_behavior_tick`.
- [How an enemy spots you](#how-does-an-enemy-spot-you) follows the sight test through first notice.
- For hearing start at [`prop_rate_audibility`](actor_props.cpp). [`actor_score_target`](actor_threat_assessment.cpp)
  gives the points for choosing a target. See also [What an actor remembers](../../docs/notes/actor_memory.md).
- [actor_firing_update.cpp](actor_firing_update.cpp) shows when an actor fires. See also the notes on
  [firing](../../docs/notes/firing.md) and on [aim and gaze](../../docs/notes/gaze.md).
- [How an enemy decides to take cover](behaviors/README.md#how-an-enemy-decides-to-take-cover) follows one decision to
  its end.
- [Faults of the original game](../../docs/notes/original_faults.md#characters-controlled-by-the-game) has a part on
  characters.
- [characters](../characters/README.md) has the units, the bodies that carry out what the actors want.

## The files

### The tick and the life of an actor

| File | What it holds |
| --- | --- |
| [ai_tick.cpp](ai_tick.cpp) [.h](../../include/ai/ai_tick.h) | Orders AI updates and idles actors when active AI is disabled |
| [ai.cpp](ai.cpp) [.h](../../include/ai/ai.h) | Starts and stops map AI, creates actors and checks threats to players |
| [actor_lifecycle.cpp](actor_lifecycle.cpp) [.h](../../include/ai/actor_lifecycle.h) | Spawns and equips actors, runs their behaviors and adjusts equipment drops on death |
| [actor_unit_management.cpp](actor_unit_management.cpp) [.h](../../include/ai/actor_unit_management.h) | Assigns controllers and teams, clears controls and releases actors from their commitments |
| [actors.cpp](actors.cpp) [.h](../../include/ai/actors.h) | Toggles aggressive pursuit and visits all actors or only awake ones |
| [actor_state_and_controls.cpp](actor_state_and_controls.cpp) [.h](../../include/ai/actor_state_and_controls.h) | Updates timers and alertness, applies orders and requests unit actions |
| [actor_location_and_unit_state.cpp](actor_location_and_unit_state.cpp) [.h](../../include/ai/actor_location_and_unit_state.h) | Refreshes locations when another part of the level loads, checks combat and controls camouflage and death |
| [actor_object_lookup.cpp](actor_object_lookup.cpp) [.h](../../include/ai/actor_object_lookup.h) | Finds the actor controlling a biped, vehicle or swarm creature |
| [actor_unit_availability.cpp](actor_unit_availability.cpp) [.h](../../include/ai/actor_unit_availability.h) | Checks whether an actor must finish an animation before acting again |
| [character_tag_accessors.cpp](character_tag_accessors.cpp) [.h](../../include/ai/character_tag_accessors.h) | Finds inherited character settings for behavior, senses, weapons, grenades and vehicles |
| [ai_bsp_initialization.cpp](ai_bsp_initialization.cpp) [.h](../../include/ai/ai_bsp_initialization.h) | Reassigns squad members, links paths to placed objects and creates flocks |
| [ai_direction_tables.cpp](ai_direction_tables.cpp) [.h](../../include/ai/ai_direction_tables.h) | Fills tables of directions around straight ahead at start-up, which no other file reads |
| [ai_actor_removal.cpp](ai_actor_removal.cpp) [.h](../../include/ai/ai_actor_removal.h) | Removes actors and their units or swarms on request or when space runs low |
| [ai_object_deletion.cpp](ai_object_deletion.cpp) [.h](../../include/ai/ai_object_deletion.h) | Clears deleted objects from memories, squads, dialogue, paths and seat reservations |

### Teammates who share what they know

| File | What it holds |
| --- | --- |
| [ai_clumps.cpp](ai_clumps.cpp) [.h](../../include/ai/ai_clumps.h) | Groups nearby allies and shares knowledge of objects, threats and casualties. For a survivor's response see [`actor_on_ally_death`](actor_props.cpp) |
| [ai_clump_iterators.cpp](ai_clump_iterators.cpp) [.h](../../include/ai/ai_clump_iterators.h) | Walks over the actors of a clump and over one actor's references to props |
| [ai_team_sides.cpp](ai_team_sides.cpp) [.h](../../include/ai/ai_team_sides.h) | Groups teams by player allegiance for shared sightings and dialogue queues |
| [ai_assault.cpp](ai_assault.cpp) [.h](../../include/ai/ai_assault.h) | Starts a group assault after three counted losses among actors marked for assault with no gap over ten seconds. Handles its end and both callouts |

### Senses, memory and threats

| File | What it holds |
| --- | --- |
| [actor_props.cpp](actor_props.cpp) [.h](../../include/ai/actor_props.h) | Tracks sights, sounds, first notice and forgetting. `actor_on_ally_death` can request retreat when a nearby leader dies or pursuit after a death in the actor's class |
| [prop_tracking_and_hazards.cpp](prop_tracking_and_hazards.cpp) [.h](../../include/ai/prop_tracking_and_hazards.h) | Updates what an actor perceives, loses and remembers and picks the hazard that it watches |
| [actor_object_knowledge.cpp](actor_object_knowledge.cpp) [.h](../../include/ai/actor_object_knowledge.h) | Compares report times, refreshes memory and restarts searches when remembered positions change |
| [actor_threat_assessment.cpp](actor_threat_assessment.cpp) [.h](../../include/ai/actor_threat_assessment.h) | Rates sight and hearing, weighs threats, chooses combat targets and checks for friendly fire |
| [ai_visibility_probes.cpp](ai_visibility_probes.cpp) [.h](../../include/ai/ai_visibility_probes.h) | Rates visibility and identifies obstructions near the observer or target |

### What the rest of the game reports to the AI

| File | What it holds |
| --- | --- |
| [ai_event_dispatch.cpp](ai_event_dispatch.cpp) [.h](../../include/ai/ai_event_dispatch.h) | Determines which actors hear gunfire, explosions and messages and triggers their reactions |
| [ai_weapon_noise.cpp](ai_weapon_noise.cpp) [.h](../../include/ai/ai_weapon_noise.h) | Alerts nearby actors to gunfire and limits repeated reports from each firing unit |
| [ai_projectile_events.cpp](ai_projectile_events.cpp) [.h](../../include/ai/ai_projectile_events.h) | Groups nearby impacts and explosions to avoid repeatedly alerting actors |
| [ai_unit_contact.cpp](ai_unit_contact.cpp) [.h](../../include/ai/ai_unit_contact.h) | Reports contact to both actors, substituting the driver for a vehicle |
| [ai_unit_damage.cpp](ai_unit_damage.cpp) [.h](../../include/ai/ai_unit_damage.h) | Updates attackers' knowledge of damage and prompts victims to react to hits |
| [ai_unit_death.cpp](ai_unit_death.cpp) [.h](../../include/ai/ai_unit_death.h) | Requests death cries, alerts nearby allies and records killings between allied teams |

### Aim, gunfire and grenades

| File | What it holds |
| --- | --- |
| [actor_aim_and_gaze.cpp](actor_aim_and_gaze.cpp) [.h](../../include/ai/actor_aim_and_gaze.h) | Turns the wishes of a behavior into directions for body, weapon and eyes |
| [actor_target_point.cpp](actor_target_point.cpp) [.h](../../include/ai/actor_target_point.h) | Chooses a target marker or the remembered torso position for aiming |
| [actor_targeting.cpp](actor_targeting.cpp) [.h](../../include/ai/actor_targeting.h) | Aims weapons, checks grenade safety and adjusts throws at release |
| [actor_firing_update.cpp](actor_firing_update.cpp) [.h](../../include/ai/actor_firing_update.h) | Tracks targets through bursts, fires both weapons and gives grenade throws priority |
| [actor_firing_patterns.cpp](actor_firing_patterns.cpp) [.h](../../include/ai/actor_firing_patterns.h) | Sets burst timing and shot direction, checks special attacks and redirects a planned grenade |
| [actor_burst_aim.cpp](actor_burst_aim.cpp) [.h](../../include/ai/actor_burst_aim.h) | Chooses where a burst starts and how shots sweep toward the target |
| [actor_grenade_preparation.cpp](actor_grenade_preparation.cpp) [.h](../../include/ai/actor_grenade_preparation.h) | Plans a grenade throw and tests whether a friend stands too near |
| [ai_projectile_clearance.cpp](ai_projectile_clearance.cpp) [.h](../../include/ai/ai_projectile_clearance.h) | Checks planned grenade throws for obstacles and friendly troops |

### Vehicles and their crews

| File | What it holds |
| --- | --- |
| [ai_vehicle_events.cpp](ai_vehicle_events.cpp) [.h](../../include/ai/ai_vehicle_events.h) | Updates seat reservations, squad membership and turret crews when riders change |
| [ai_player_vehicle_events.cpp](ai_player_vehicle_events.cpp) [.h](../../include/ai/ai_player_vehicle_events.h) | Expires distant players' seat reservations and requests dialogue after landings or rollovers |

### Records and declarations

| File | What it holds |
| --- | --- |
| [actor_datum.h](../../include/ai/actor_datum.h) | Actor records for perception, behavior, movement, combat and unit orders |
| [ai_globals_definition.h](../../include/ai/ai_globals_definition.h) | Shared settings for threat, combat strength, jumping, assault timing and dialogue |
| [ai_actor.h](../../include/ai/ai_actor.h) | Object records and permitted behavior flags for actors controlling units |
| [ai_actor_traversal.h](../../include/ai/ai_actor_traversal.h) | Iterator and calls for visiting all actors or only awake actors |
| [props.h](../../include/ai/props.h) | Shared records of known objects and individual actors' observations and tracking details |
| [prop_tracking_samples.h](../../include/ai/prop_tracking_samples.h) | Observation records and calls for judging object distance and approach |
| [actor_shared_records.h](../../include/ai/actor_shared_records.h) | A search for a firing position, and calls for routes, script points and target scores |
| [actor_vehicle_slots.h](../../include/ai/actor_vehicle_slots.h) | Records for collecting allies, choosing seats, getting in and righting vehicles |
| [ai_object_iterators.h](../../include/ai/ai_object_iterators.h) | The record of a swarm and calls to visit its creatures |
| [campaign_ai_players.h](../../include/ai/campaign_ai_players.h) | The AI's records of campaign players. It checks two slots, or four when the port has more than two campaign players |
