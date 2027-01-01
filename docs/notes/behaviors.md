# How a character decides what to do

A character that the game controls normally has an actor. A swarm shares one. Fighting, taking
cover and holding a post are behaviors. The behaviors stand in a tree. On a decision tick the actor
walks down this tree from the root and tries to pick one child at each level. The last behavior can request
movement, aim and fire. [`actor_update_weapon_fire`](../../src/ai/actor_firing_update.cpp) can refuse.
See [which file holds what](#which-file-holds-what).

All behaviors are listed in `g_actor_behavior_handler_table` in
[actor_behavior.cpp](../../src/ai/behaviors/actor_behavior.cpp). There are three kinds.

- A group has a list of children and picks one of them.
- An action has no children. It tells the actor what to do.
- A trigger is a question. It names the behavior that should start, or none. Some triggers do their
  work by themselves and always answer "none". The ones that throw grenades are like that.

## One tick

[`actor_run_behavior_tick`](../../src/ai/actor_lifecycle.cpp) runs for each active actor.
It skips the steps below if `can_update` is false.

1. The actor looks around, [remembers](actor_memory.md) and rates its enemies.
2. Its orders from the last tick are cleared, but not the place it walks to.
3. `actor_behavior_run_decision_step` walks the tree.
4. The game calls the last action's tick and then its control update if it has them. It can ask
   to aim, look, crouch or fire.
5. For a unit the wishes become movement, [gaze](gaze.md) and [shots](firing.md). A swarm has its own update.

## Walking the tree

The walk stands in [actor_behavior_choice.cpp](../../src/ai/behaviors/actor_behavior_choice.cpp). An actor remembers
its branch as a stack of up to four running behaviors (`k_actor_behavior_depth`). A swarm has a root of
its own.

`actor_behavior_run_decision_step` starts at the root each time it runs.

- It asks a group for its choice. If the running child goes on, the walk steps down to it. If a new
  child starts successfully, whatever ran at its level and below is stopped.
- If a group has nothing to offer, it is barred for the rest of this tick. The walk goes back up one
  level, and the parent chooses again.
- At the end of a branch it asks the behavior whether it can work now. If not, that one is barred for
  this tick, and the parent chooses again.

The actor can try another choice in the same tick. The walk ends when an action accepts
or the root runs out of choices.

### How a group picks

Nearly all groups use `actor_behavior_choose_prioritized`.

1. The running child's `evaluate` can continue, stop, name a replacement or end the whole
   group. Without `evaluate` the child continues.
2. If the child continues or names a replacement, earlier children allowed to interrupt
   get a chance to take over. The first with priority above 1 wins.
3. If there is no running child or it stops without a replacement, the group searches
   from the start of the list. It stops at the first priority above 1. If none is above 1,
   the first child with 1 wins.

A trigger that names an enabled behavior counts as 3. The joint search goes through its children one after
another instead (`actor_behavior_choose_sequential`), and the search of a single actor starts over at
the end (`actor_behavior_choose_looping`).

A child is asked only if it may run at all (`actor_behavior_get_child_priority`):

- Its mask fits: how alert the actor is, and whether it is on foot, drives or rides along.
- The style allows it. `actor_behavior_get_allowed_types` starts with the command script's
  override, the squad's allowed behaviors or all behaviors, in that order. A vehicle's style
  narrows the set unless the actor is in a boarding seat. Without an applicable vehicle
  style, the character's own style can narrow the set.
- Its clock has run out. Some children are asked only every second or so, and some just in the tick
  in which their group starts.

### The root

The order of `g_actor_behavior_root_child_table` is the order of importance:

1. Reeling from a blast, then the command script of the level.
2. Diving from a danger, smashing an obstacle, retreating, keeping away from a danger.
3. Leaving, stopping or crouching in a vehicle.
4. Cover.
5. Getting into a vehicle, turning one over, fetching a gunner.
6. Combat, then keeping away from a danger as a driver.
7. What comes after a fight, the default group, and standing by.

Some kinds of actor have extra children (`g_actor_behavior_overrides_table`). The elite and the grunt can
join an assault, for example.

The groups for cover and for retreat give themselves no priority. Only a trigger starts them. The
trigger can run deep in combat. Both groups name the root as their required parent
(`wanted_type`). `actor_behavior_get_insert_level` puts the group just below the root,
or below a running command script if it finds one first on the way up. This stops combat.

## What the functions of a behavior do

The fields are in `s_slot_handler` and `s_slot_action_handler` in [slot_handler.h](../../include/ai/behaviors/slot_handler.h).

| Field | Usual ending of the name | When | What it does |
| --- | --- | --- | --- |
| `priority` | `_priority` | The parent looks for a child | Says how much it wants to run. 0 is no |
| `start` | `_start` | It was chosen | Prepares its state. False means no, and nothing is stopped yet |
| `evaluate` | `_evaluate` | Each tick, before the children in front of it are asked | Goes on, ends or hands over |
| `on_decision` | `_move` | Each tick, at the end of the walk | Chooses where to go. False sends the walk back up |
| `on_behavior_tick` | `_tick` | After the walk | Counts and calls out |
| `on_control_update` | `_control` | Last | Aims, looks, crouches, asks to fire |
| `stop` | `_stop` | Something else takes its place | Gives back what it held |

Each running behavior has 52 bytes for its own state in the actor (`s_slot`).

## Requests from outside

`actor_behavior_queue_request` can offer a group an extra child first or last in the list,
or before, after or in place of a named child. The child still needs its own priority.
An actor holds up to three requests. Their timers count down only when an action accepts.

| Event | Offered behavior | Function |
| --- | --- | --- |
| A projectile sticks to the actor | `flee_projectile`, `threat_aggression` | `actor_update_tracked_hazard` in [prop_tracking_and_hazards.cpp](../../src/ai/prop_tracking_and_hazards.cpp) |
| A leader or one of its own kind dies | `retreat_leader`, `retreat_casualty`, `lone_aggression` | `actor_on_ally_death` in [actor_props.cpp](../../src/ai/actor_props.cpp) |
| It is startled, or finds a dead friend | `retreat_surprise`, `ally_body` | `actor_raise_surprise_level`, `actor_on_finding_ally_body`, same file |
| Its alert state jumps from below 2 to at least 3 | `wait` | `actor_update_alert_state` in [actor_threat_assessment.cpp](../../src/ai/actor_threat_assessment.cpp) |
| Its route is blocked by something it can shoot | `shoot_obstacle` | `path_finalize_actor_route` in [path.cpp](../../src/ai/movement/path.cpp) |
| Its searches for a place find nothing in reach | `path_recovery` | `actor_update_movement` in [actor_movement.cpp](../../src/ai/movement/actor_movement.cpp) |

## Behaviors for several

Some behaviors are for several actors: `stalk`, `joint_search`, `share_sightings`, `cover_regroup`,
`joint_rally`, `vehicle_enter`, `vehicle_flip`, `hold_formation` and `provoke_ally`.
[ai_joint_behaviors.cpp](../../src/ai/behaviors/ai_joint_behaviors.cpp) brings the actors together.

1. The actor that starts the behavior leads it. `joint_initiate` for an action or
   `joint_group_initiate` for a group gathers candidates and invites them for a set time.
   If there are too few candidates, the behavior does not start.
2. Each invited actor chooses through its own tree. Some behaviors check invitations
   when setting their priority. Others, such as `joint_rally`, have a fixed priority
   and check invitations when they start. An actor holds up to four invitations.
3. When all have answered or the time is over, those who came begin, up to the group's limit.
   If they are too few, it ends.

## An example: throwing a grenade

1. `actor_behavior_infantry_grenade_trigger` or `actor_behavior_vehicle_grenade_trigger` decides. Both are
   triggers of the combat group, in [actor_behavior_rally.cpp](../../src/ai/behaviors/actor_behavior_rally.cpp). The
   actor must see its target or have just lost it. The target's vehicle determines which
   trigger can plan the throw. Difficulty scales both the wait between throws and the chance
   of a throw each tick. The `_campaign_modifier_grenades_without_pause` modifier skips the
   wait and sets the chance to 0.5 for a target on foot or 1 for a target in a vehicle.
2. `actor_plan_grenade_throw` in
   [actor_grenade_preparation.cpp](../../src/ai/actor_grenade_preparation.cpp) needs a throw animation
   and a point in range and not behind the actor. The actor rejects the throw if it finds a friend
   inside the larger of `friend_radius` and `enemy_radius` around that point.
3. `actor_prepare_grenade_throw`, in the same file, works out the arc and tests it.
4. [`actor_update_weapon_fire`](../../src/ai/actor_firing_update.cpp) calls `actor_refresh_grenade_throw`
   to plan the throw again. It checks for zero `recent_body_damage` and an animation that
   allows a new action before replanning. If that succeeds, it asks the unit to throw. A pending attempt
   takes priority over [gunfire](firing.md) even if the attempt fails.

## Which file holds what

The names are those of the numbers in [actor_behavior.h](../../include/ai/behaviors/actor_behavior.h), without
`_behavior_`. A function is called `actor_behavior_` plus this name or one close to it. Triggers end
with `_trigger`.

| What it is about | Groups and behaviors | Triggers | File |
| --- | --- | --- | --- |
| The tree, small behaviors | `top`, `default`, `at_rest`, `wait`, `point_circuit`, `close_approach` | | [actor_behavior.cpp](../../src/ai/behaviors/actor_behavior.cpp) |
| Fighting | `combat`, `ranged_attack` | | [actor_behavior_combat.cpp](../../src/ai/behaviors/actor_behavior_combat.cpp), [actor_firing_position_update.cpp](../../src/ai/fighting_places/actor_firing_position_update.cpp) |
| Striking and leaping | `melee`, `leap_melee` | `aggression_trigger`, `lone_aggression`, `threat_aggression` | [actor_behavior_melee.cpp](../../src/ai/behaviors/actor_behavior_melee.cpp) |
| Striking a vehicle from above | `vehicle_melee` | | [actor_behavior_vehicle_melee.cpp](../../src/ai/behaviors/actor_behavior_vehicle_melee.cpp) |
| **Grenades**, crouching under fire, the way back into a fight | `retreat_wait`, `rally`, `joint_rally` | **`infantry_grenade`, `vehicle_grenade`**, `crouch_trigger`, `squad_area_trigger`, `rally_range`, `rally_attention` | [actor_behavior_rally.cpp](../../src/ai/behaviors/actor_behavior_rally.cpp) |
| Something stuck to it | `flee_projectile` | | [actor_behavior_flee_projectile.cpp](../../src/ai/behaviors/actor_behavior_flee_projectile.cpp) |
| Searching together | `joint_search` | | [actor_behavior_joint_search.cpp](../../src/ai/behaviors/actor_behavior_joint_search.cpp) |
| Retreat triggers | | `retreat_shield`, `retreat_pressure`, `retreat_proximity`, `retreat_outmatched`, `retreat_overheat`, `retreat_surprise`, `retreat_leader`, `retreat_casualty`, `retreat_rally`, `retreat_grenade` | [actor_behavior_retreat_triggers.cpp](../../src/ai/behaviors/actor_behavior_retreat_triggers.cpp) |
| The group for retreat | `retreat_group` | | [actor_behavior_retreat_group.cpp](../../src/ai/behaviors/actor_behavior_retreat_group.cpp) |
| The retreat itself | `retreat` | | [actor_behavior_retreat.cpp](../../src/ai/behaviors/actor_behavior_retreat.cpp), [actor_behavior_retreat_start.cpp](../../src/ai/behaviors/actor_behavior_retreat_start.cpp), [actor_retreat_movement.cpp](../../src/ai/behaviors/actor_retreat_movement.cpp) |
| **Cover triggers** and [how to choose a place](../../src/ai/fighting_places/README.md#what-makes-a-good-hiding-place), the next place to search | `cover_group`, `search_area` | `cover_pressure`, `cover_proximity`, `cover_outmatched`, `cover_unreachable`, `cover_vehicle`, `cover_rear`, `cover_passenger`, `cover_melee` | [actor_behavior_cover_triggers.cpp](../../src/ai/behaviors/actor_behavior_cover_triggers.cpp) |
| Being in cover, a better place for a vehicle | `take_cover`, `peek`, `vehicle_reposition` | | [actor_behavior_take_cover.cpp](../../src/ai/behaviors/actor_behavior_take_cover.cpp) |
| Leaving cover together | `cover_regroup` | | [actor_behavior_cover_regroup.cpp](../../src/ai/behaviors/actor_behavior_cover_regroup.cpp) |
| Withdrawing to a perch, covering a friend | `cover_wait`, `support_ally` | | [actor_behavior_cover_wait.cpp](../../src/ai/behaviors/actor_behavior_cover_wait.cpp) |
| Keeping away from a danger | `avoid_threat`, `driver_evasion` | `evade_trigger` | [actor_behavior_evasion.cpp](../../src/ai/behaviors/actor_behavior_evasion.cpp), [actor_driver_evasion_control.cpp](../../src/ai/behaviors/actor_driver_evasion_control.cpp) |
| Diving from a danger | | `dive_trigger` | [actor_behavior_dive_trigger.cpp](../../src/ai/behaviors/actor_behavior_dive_trigger.cpp) |
| Reeling from a blast | `impulse_reaction` | | [actor_behavior_impulse_reaction.cpp](../../src/ai/behaviors/actor_behavior_impulse_reaction.cpp) |
| After a fight, **a grenade at the last sighting** | `after_combat`, `after_combat_allies`, `ally_body`, `enemy_body`, `regroup` | `grenade_probe`, `inspect_trigger` | [actor_behavior_postcombat.cpp](../../src/ai/behaviors/actor_behavior_postcombat.cpp) |
| Searching alone, asking for covering fire | `target_search`, `after_search` | `request_support` | [actor_behavior_target_search.cpp](../../src/ai/behaviors/actor_behavior_target_search.cpp) |
| Going to the last known place, overlooking it | `track_target`, `inspect` | | [actor_behavior_track_target.cpp](../../src/ai/behaviors/actor_behavior_track_target.cpp), [actor_behavior_inspect.cpp](../../src/ai/behaviors/actor_behavior_inspect.cpp) |
| Telling others, pausing with them | `share_sightings`, `group_pause` | | [actor_behavior_share_sightings.cpp](../../src/ai/behaviors/actor_behavior_share_sightings.cpp), [actor_behavior_group_pause.cpp](../../src/ai/behaviors/actor_behavior_group_pause.cpp) |
| Firing at a hidden target, sneaking up on one | `suppressive_fire`, `stalk` | | [actor_behavior_suppressive_fire.cpp](../../src/ai/behaviors/actor_behavior_suppressive_fire.cpp), [actor_behavior_stalk.cpp](../../src/ai/behaviors/actor_behavior_stalk.cpp) |
| Objects in the way | `shoot_obstacle`, `shoot_blocker`, `blocker_leap` | `smash_obstacle` | [actor_behavior_shoot_object.cpp](../../src/ai/behaviors/actor_behavior_shoot_object.cpp), [actor_behavior_smash_obstacle.cpp](../../src/ai/behaviors/actor_behavior_smash_obstacle.cpp), [actor_behavior_blocker_leap.cpp](../../src/ai/behaviors/actor_behavior_blocker_leap.cpp) |
| An assault, a weapon on its stand | `group_assault`, `deploy_weapon` | | [actor_behavior_group_assault.cpp](../../src/ai/behaviors/actor_behavior_group_assault.cpp), [actor_behavior_deploy_weapon.cpp](../../src/ai/behaviors/actor_behavior_deploy_weapon.cpp) |
| Taunting, **choosing a weapon** | `taunt` | `choose_weapon` | [actor_behavior_taunt.cpp](../../src/ai/behaviors/actor_behavior_taunt.cpp) |
| Holding a post | `hold_position`, `standby` | `never_trigger` | [actor_behavior_hold_position.cpp](../../src/ai/behaviors/actor_behavior_hold_position.cpp) |
| Moving with the squad | `squad_area`, `patrol_route`, `follow_leader`, `hold_formation` | | [actor_behavior_squad_area.cpp](../../src/ai/behaviors/actor_behavior_squad_area.cpp), [actor_behavior_patrol.cpp](../../src/ai/behaviors/actor_behavior_patrol.cpp), [actor_behavior_follow_leader.cpp](../../src/ai/behaviors/actor_behavior_follow_leader.cpp), [actor_behavior_formation.cpp](../../src/ai/behaviors/actor_behavior_formation.cpp) |
| A grunt annoys an elite | `provoke_ally` | | [actor_behavior_provoke_ally.cpp](../../src/ai/behaviors/actor_behavior_provoke_ally.cpp) |
| Orders of a script, getting unstuck, ending at once | `command_script`, `path_recovery`, `immediate_finish` | | [actor_behavior_command_script.cpp](../../src/ai/behaviors/actor_behavior_command_script.cpp), [actor_behavior_path_recovery.cpp](../../src/ai/behaviors/actor_behavior_path_recovery.cpp), [actor_behavior_immediate_finish.cpp](../../src/ai/behaviors/actor_behavior_immediate_finish.cpp) |
| Getting into a vehicle | `vehicle_enter` | `player_vehicle`, `vehicle_reentry`, `vehicle_seek`, `vehicle_patrol`, `vehicle_area`, `vehicle_crouch` | [actor_behavior_vehicle_enter.cpp](../../src/ai/behaviors/actor_behavior_vehicle_enter.cpp) |
| Boarding an enemy's vehicle, turning one over | `boarding_vehicle`, `vehicle_flip` | | [actor_behavior_vehicle_board.cpp](../../src/ai/behaviors/actor_behavior_vehicle_board.cpp), [actor_behavior_vehicle_flip.cpp](../../src/ai/behaviors/actor_behavior_vehicle_flip.cpp) |
| Driving, stopping, getting out | `vehicle_combat`, `vehicle_halt`, `vehicle_collect` | `vehicle_exit`, `vehicle_escape` | [actor_behavior_vehicle_crew.cpp](../../src/ai/behaviors/actor_behavior_vehicle_crew.cpp), [actor_behavior_vehicle_collect.cpp](../../src/ai/behaviors/actor_behavior_vehicle_collect.cpp) |
| Charging and ramming | `vehicle_charging`, `vehicle_ram` | | [actor_driver_pursuit_and_ramming.cpp](../../src/ai/behaviors/actor_driver_pursuit_and_ramming.cpp) |
| Swarms, a body that sets a creature free | `swarm_root`, `swarm_attack`, `swarm_hold_distance`, `swarm_scatter`, `release_creature` | `swarm_claim_body` | [swarm_behaviors.cpp](../../src/ai/swarms/swarm_behaviors.cpp), [actor_behavior_release_creature.cpp](../../src/ai/behaviors/actor_behavior_release_creature.cpp), [actor_behavior_release_creature_spawn.cpp](../../src/ai/behaviors/actor_behavior_release_creature_spawn.cpp) |

What goes wrong with characters is in
[Faults of the original game](original_faults.md#characters-controlled-by-the-game).
