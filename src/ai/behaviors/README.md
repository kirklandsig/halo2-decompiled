# Behaviors: how an actor chooses what to do

An actor is the mind of a character. A behavior is one thing that it can do: fight, take cover, hold a post, board a
vehicle. Behaviors stand in a tree. A group has children and picks one. An action does something. A trigger names the
behavior to start, or none. The branch that an actor follows is a stack of up to four behaviors, from the root group
down to an action. For a request to shoot, [`actor_update_weapon_fire`](../actor_firing_update.cpp) checks permission.

## How it works

1. Each tick [`actor_behavior_run_decision_step`](actor_behavior_choice.cpp) walks down from the root. A group keeps its
   running child or takes another. A choice that fails is barred for this tick, and the parent chooses again.
2. Most groups use [`actor_behavior_choose_prioritized`](actor_behavior_choice.cpp). The running child says whether to
   go on. An earlier child can interrupt it if its entry allows that and its priority is above 1. When the running
   child finishes, the first child above 1 wins, or else the first with 1. The root's default list for units is
   `g_actor_behavior_root_child_table` in [actor_behavior.cpp](actor_behavior.cpp).
3. [`actor_behavior_get_child_priority`](actor_behavior_choice.cpp) asks a child only if it fits the actor's alertness
   and seat, if the actor's style allows it and if any delay has passed. Some children get a check only
   when the group starts. A style is a set of allowed behaviors.
4. [`actor_behavior_start_at_level`](actor_behavior.cpp) tries to start the chosen behavior. Only if it succeeds does
   it stop the old behaviors, from the deepest level back up to the level of the new one.
5. An event can offer a child to a group for some ticks ([`actor_behavior_queue_request`](actor_behavior.cpp)).
   Behaviors for several actors begin with invitations ([ai_joint_behaviors.cpp](ai_joint_behaviors.cpp)).

### How an enemy decides to take cover

1. Threats and hits raise the actor's pressure, `smoothed_threat`
   ([`actor_update_threat_and_friendly_fire`](../actor_threat_assessment.cpp)).
2. The combat group's default list in [actor_behavior_combat.cpp](actor_behavior_combat.cpp)
   begins with an evasion and the reasons for cover.
   [`actor_behavior_cover_pressure_trigger`](actor_behavior_cover_triggers.cpp) checks an actor on foot. It needs a
   target and must be past the wait since the last trigger or exit from cover. Pressure must reach its minimum, and
   health and shields must each be at or below their limits. Aggressive pursuit or a visible target too near rules
   out this trigger. Otherwise pressure sets the chance of taking cover this tick.
   Other triggers ask about an enemy that is stronger, too near or out of reach. Those for drivers ask about an enemy
   behind, damage to the vehicle or a player aboard with less than a quarter of its shields left. The character's tag,
   its record in the map file, supplies the pressure and vitality limits.
3. The trigger names the cover group, which replaces combat.
   [`actor_behavior_cover_group_choose`](actor_behavior_cover_triggers.cpp) goes through its list by priority. Its default list puts
   boarding, a blow, a vehicle grenade, crouching, driver evasion, evasion and moving the vehicle before taking cover.
4. [`actor_behavior_cover_move`](actor_behavior_take_cover.cpp) waits for the actor's turn to plan a path. Then
   [`actor_find_and_enter_cover`](actor_behavior_take_cover.cpp) looks for cover markers unless the actor is waiting
   for its squad. [`actor_collect_object_cover_positions`](actor_behavior_take_cover.cpp) checks up to 20 objects
   whose bounding spheres touch a search sphere of radius four world units. It takes markers from the nearest object
   that allows cover and can supply firing positions.
   [`actor_find_firing_position`](../fighting_places/actor_firing_position_request.cpp) weighs the resulting positions
   against the squad's places in the level by [the rules for a hiding
   place](../fighting_places/README.md#what-makes-a-good-hiding-place).
5. [`actor_move_to_cover_position`](actor_behavior_take_cover.cpp) sends the actor to the winner. On arrival
   [`actor_behavior_cover_face_and_take`](actor_behavior_take_cover.cpp) waits until the unit faces the right way
   before asking for the cover pose. Without a pose it asks the unit to crouch.
6. [`actor_behavior_cover_tick`](actor_behavior_take_cover.cpp) usually waits for the timer to run out and the shields
   to recover. Aggressive pursuit can end the wait early. An unreachable target or an order to wait indefinitely
   keeps the actor in cover. Losing the target makes it ready to leave.
   [`actor_behavior_cover_evaluate`](actor_behavior_take_cover.cpp) can propose a peek, leaning out to shoot,
   if the actor is in cover with a pose and allowed to peek.
   An invitation to leave with allies takes precedence.

## Where to start

- [actor_behavior.cpp](actor_behavior.cpp) shows the table of all behaviors and the root's list.
- [actor_behavior_choice.cpp](actor_behavior_choice.cpp) shows the walk, and which children a class of actors adds or
  replaces.
- [actor_behavior_retreat_triggers.cpp](actor_behavior_retreat_triggers.cpp) shows the reasons to run instead.
- [slot_handler.h](../../../include/ai/behaviors/slot_handler.h) shows the callbacks that make up a behavior.
- [How a character decides what to do](../../../docs/notes/behaviors.md) explains the walk in detail.
- [movement](../movement/README.md) takes the actor to the place that a behavior chose.

## The files

### The choice and the stack

| File | What it holds |
| --- | --- |
| [actor_behavior_choice.cpp](actor_behavior_choice.cpp) [.h](../../../include/ai/behaviors/actor_behavior_choice.h) | Walks down the tree each tick and lists what some classes of actors do differently |
| [actor_behavior.cpp](actor_behavior.cpp) [.h](../../../include/ai/behaviors/actor_behavior.h) | Maps behavior numbers to handlers, manages the stack and queues requests |
| [ai_joint_behaviors.cpp](ai_joint_behaviors.cpp) [.h](../../../include/ai/behaviors/ai_joint_behaviors.h) | Invites actors to do something together and decides when enough have come |
| [actor_behavior_slot_search.cpp](actor_behavior_slot_search.cpp) | Finds an actor's unexpired invitations to do something together with others |
| [actor_behavior_command_script.cpp](actor_behavior_command_script.cpp) [.h](../../../include/ai/behaviors/actor_behavior_command_script.h) | Runs scripted actions in sequence and finds the level of a behavior in an actor's stack |
| [actor_behavior_immediate_finish.cpp](actor_behavior_immediate_finish.cpp) [.h](../../../include/ai/behaviors/actor_behavior_immediate_finish.h) | Supplies an evaluation callback that always reports completion |

### Fighting

| File | What it holds |
| --- | --- |
| [actor_behavior_combat.cpp](actor_behavior_combat.cpp) [.h](../../../include/ai/behaviors/actor_behavior_combat.h) | Chooses attacks, checks firing lines and coordinates crouching, shooting and combat calls |
| [actor_behavior_melee.cpp](actor_behavior_melee.cpp) [.h](../../../include/ai/behaviors/actor_behavior_melee.h) | Directs aggressive pursuit and times running and leaping strikes against moving targets |
| [actor_behavior_stalk.cpp](actor_behavior_stalk.cpp) [.h](../../../include/ai/behaviors/actor_behavior_stalk.h) | Times a crouching approach and switches to melee when the target is close |
| [actor_behavior_suppressive_fire.cpp](actor_behavior_suppressive_fire.cpp) [.h](../../../include/ai/behaviors/actor_behavior_suppressive_fire.h) | Fires at the last sighting and checks target displacement after a delay |
| [actor_behavior_deploy_weapon.cpp](actor_behavior_deploy_weapon.cpp) [.h](../../../include/ai/behaviors/actor_behavior_deploy_weapon.h) | Chooses a deployment point, plants the weapon and tries to take the gunner seat |
| [actor_behavior_taunt.cpp](actor_behavior_taunt.cpp) [.h](../../../include/ai/behaviors/actor_behavior_taunt.h) | Has an actor taunt after damage and choose a weapon between bursts |
| [actor_behavior_group_assault.cpp](actor_behavior_group_assault.cpp) [.h](../../../include/ai/behaviors/actor_behavior_group_assault.h) | Chooses assault tactics and reports target sightings to keep the assault going |

### Cover

| File | What it holds |
| --- | --- |
| [actor_behavior_cover_triggers.cpp](actor_behavior_cover_triggers.cpp) [.h](../../../include/ai/behaviors/actor_behavior_cover_triggers.h) | The cover group, the triggers for cover and the search of an area |
| [actor_behavior_take_cover.cpp](actor_behavior_take_cover.cpp) [.h](../../../include/ai/behaviors/actor_behavior_take_cover.h) | Directs actors into cover, times peeks to shoot and repositions vehicles |
| [actor_behavior_cover_wait.cpp](actor_behavior_cover_wait.cpp) [.h](../../../include/ai/behaviors/actor_behavior_cover_wait.h) | Withdraws to a perch or supports an ally with direct or suppressive fire |
| [actor_behavior_cover_regroup.cpp](actor_behavior_cover_regroup.cpp) [.h](../../../include/ai/behaviors/actor_behavior_cover_regroup.h) | Gathers nearby allies whose time in cover is ending and coordinates their departure |

### Retreat and rally

| File | What it holds |
| --- | --- |
| [actor_behavior_retreat_triggers.cpp](actor_behavior_retreat_triggers.cpp) [.h](../../../include/ai/behaviors/actor_behavior_retreat_triggers.h) | Tests the reasons to retreat, such as a hot weapon, pressure, low shields or losses |
| [actor_behavior_retreat_group.cpp](actor_behavior_retreat_group.cpp) [.h](../../../include/ai/behaviors/actor_behavior_retreat_group.h) | Holds the threat that an actor withdraws from and picks a grenade, retreat, rally or wait |
| [actor_behavior_retreat_start.cpp](actor_behavior_retreat_start.cpp) [.h](../../../include/ai/behaviors/actor_behavior_retreat_start.h) | Starts retreat from the current threat or continues fleeing a previously specified actor |
| [actor_behavior_retreat.cpp](actor_behavior_retreat.cpp) [.h](../../../include/ai/behaviors/actor_behavior_retreat.h) | Seeks firing positions farther from a threat and checks whether the actor reaches safety |
| [actor_behavior_rally.cpp](actor_behavior_rally.cpp) [.h](../../../include/ai/behaviors/actor_behavior_rally.h) | Ends a retreat by a rally. Triggers for crouching, grenades and a move to a squad's area |
| [actor_retreat_movement.cpp](actor_retreat_movement.cpp) [.h](../../../include/ai/behaviors/actor_retreat_movement.h) | Rejects exposed destinations after the minimum retreat time and requests replacements |

### Danger and injury

| File | What it holds |
| --- | --- |
| [actor_behavior_evasion.cpp](actor_behavior_evasion.cpp) [.h](../../../include/ai/behaviors/actor_behavior_evasion.h) | Moves an actor or a driver away from a hazard and plays dives and sideways dodges |
| [actor_behavior_dive_trigger.cpp](actor_behavior_dive_trigger.cpp) [.h](../../../include/ai/behaviors/actor_behavior_dive_trigger.h) | Decides when to dive away from dangerous units, projectiles and vehicles |
| [actor_dive_direction.cpp](actor_dive_direction.cpp) [.h](../../../include/ai/behaviors/actor_dive_direction.h) | Compares possible landings against a hazard's predicted path to choose a dive |
| [actor_behavior_flee_projectile.cpp](actor_behavior_flee_projectile.cpp) [.h](../../../include/ai/behaviors/actor_behavior_flee_projectile.h) | Makes an actor with a projectile stuck to it run about in panic |
| [actor_behavior_impulse_reaction.cpp](actor_behavior_impulse_reaction.cpp) [.h](../../../include/ai/behaviors/actor_behavior_impulse_reaction.h) | Stops firing, requests a reaction pose and scales its duration by blast strength |
| [actor_behavior_release_creature.cpp](actor_behavior_release_creature.cpp) [.h](../../../include/ai/behaviors/actor_behavior_release_creature.h) | Keeps a biped walking briefly before releasing a creature when it cannot fight |
| [actor_behavior_release_creature_spawn.cpp](actor_behavior_release_creature_spawn.cpp) [.h](../../../include/ai/behaviors/actor_behavior_release_creature_spawn.h) | Spawns a creature into a nearby swarm or its dying host's squad |

### Searching for a lost target

| File | What it holds |
| --- | --- |
| [actor_behavior_target_search.cpp](actor_behavior_target_search.cpp) [.h](../../../include/ai/behaviors/actor_behavior_target_search.h) | Repeats the steps of one actor's search and lists the areas searched |
| [actor_behavior_joint_search.cpp](actor_behavior_joint_search.cpp) [.h](../../../include/ai/behaviors/actor_behavior_joint_search.h) | Lets teammates search for one target together with a shared sighting and a time limit |
| [actor_behavior_track_target.cpp](actor_behavior_track_target.cpp) [.h](../../../include/ai/behaviors/actor_behavior_track_target.h) | Sends actors to investigate a target's last known position and report their findings |
| [actor_behavior_inspect.cpp](actor_behavior_inspect.cpp) [.h](../../../include/ai/behaviors/actor_behavior_inspect.h) | Finds an overlook or corner from which to check a lost target's location |
| [actor_behavior_share_sightings.cpp](actor_behavior_share_sightings.cpp) [.h](../../../include/ai/behaviors/actor_behavior_share_sightings.h) | Shares the latest investigation point and search direction among actors pursuing one target |
| [actor_behavior_group_pause.cpp](actor_behavior_group_pause.cpp) [.h](../../../include/ai/behaviors/actor_behavior_group_pause.h) | Synchronizes pauses when enough nearby actors of the same class join a search |

### Posts, marches and quiet times

| File | What it holds |
| --- | --- |
| [actor_behavior_hold_position.cpp](actor_behavior_hold_position.cpp) [.h](../../../include/ai/behaviors/actor_behavior_hold_position.h) | Keeps or replaces a post and fires from it. Holds the group for actors on standby |
| [actor_behavior_squad_area.cpp](actor_behavior_squad_area.cpp) [.h](../../../include/ai/behaviors/actor_behavior_squad_area.h) | Moves between firing positions in assigned squad areas and remembers positions already reached |
| [actor_behavior_patrol.cpp](actor_behavior_patrol.cpp) [.h](../../../include/ai/behaviors/actor_behavior_patrol.h) | Guides foot and vehicle patrols through squad areas and remembers recent destinations |
| [actor_behavior_follow_leader.cpp](actor_behavior_follow_leader.cpp) [.h](../../../include/ai/behaviors/actor_behavior_follow_leader.h) | Sends stragglers to firing positions near their leader and along its route |
| [actor_behavior_formation.cpp](actor_behavior_formation.cpp) [.h](../../../include/ai/behaviors/actor_behavior_formation.h) | Assigns places around a leader and coordinates movement and firing during the advance |
| [actor_behavior_postcombat.cpp](actor_behavior_postcombat.cpp) [.h](../../../include/ai/behaviors/actor_behavior_postcombat.h) | Visits to the fallen, regrouping, and two triggers of the joint search |
| [actor_behavior_provoke_ally.cpp](actor_behavior_provoke_ally.cpp) [.h](../../../include/ai/behaviors/actor_behavior_provoke_ally.h) | Brings two allies together and starts a retreat when one flinches |

### When something is in the way

| File | What it holds |
| --- | --- |
| [actor_behavior_smash_obstacle.cpp](actor_behavior_smash_obstacle.cpp) [.h](../../../include/ai/behaviors/actor_behavior_smash_obstacle.h) | Times a blow at an obstacle and picks the side with room for it |
| [actor_behavior_shoot_object.cpp](actor_behavior_shoot_object.cpp) [.h](../../../include/ai/behaviors/actor_behavior_shoot_object.h) | Directs fire at obstacles blocking the route or the view of a target |
| [actor_behavior_blocker_leap.cpp](actor_behavior_blocker_leap.cpp) [.h](../../../include/ai/behaviors/actor_behavior_blocker_leap.h) | Finds a landing spot atop an obstacle and jumps to regain sight |
| [actor_behavior_path_recovery.cpp](actor_behavior_path_recovery.cpp) [.h](../../../include/ai/behaviors/actor_behavior_path_recovery.h) | Tries short moves toward visible objects or across clear ground when stuck |

### Vehicles and their crews

| File | What it holds |
| --- | --- |
| [actor_behavior_vehicle_enter.cpp](actor_behavior_vehicle_enter.cpp) [.h](../../../include/ai/behaviors/actor_behavior_vehicle_enter.h) | Chooses vehicles, reserves seats and walks to them. Holds the triggers for a driver's patrol |
| [actor_behavior_vehicle_crew.cpp](actor_behavior_vehicle_crew.cpp) [.h](../../../include/ai/behaviors/actor_behavior_vehicle_crew.h) | Directs drivers to collect gunners and fight and decides when riders leave |
| [actor_behavior_vehicle_collect.cpp](actor_behavior_vehicle_collect.cpp) [.h](../../../include/ai/behaviors/actor_behavior_vehicle_collect.h) | Stops the driver near an ally and hands pickup to vehicle entry |
| [actor_behavior_vehicle_board.cpp](actor_behavior_vehicle_board.cpp) [.h](../../../include/ai/behaviors/actor_behavior_vehicle_board.h) | Chooses a boarding seat, approaches the vehicle and attempts to displace its rider |
| [actor_behavior_vehicle_melee.cpp](actor_behavior_vehicle_melee.cpp) [.h](../../../include/ai/behaviors/actor_behavior_vehicle_melee.h) | Guides flying attackers above vehicles or riders and requests melee strikes within reach |
| [actor_behavior_vehicle_flip.cpp](actor_behavior_vehicle_flip.cpp) [.h](../../../include/ai/behaviors/actor_behavior_vehicle_flip.h) | Positions one or three actors beside an overturned vehicle and coordinates their push |
| [vehicle_boarding_seats.cpp](vehicle_boarding_seats.cpp) [.h](../../../include/ai/behaviors/vehicle_boarding_seats.h) | Ranks available boarding seats for an actor trying to reach a vehicle occupant |
| [actor_driver_pursuit_and_ramming.cpp](actor_driver_pursuit_and_ramming.cpp) [.h](../../../include/ai/behaviors/actor_driver_pursuit_and_ramming.h) | Directs drivers to pursue targets, commit to a ram or seek firing positions |
| [actor_driver_evasion_control.cpp](actor_driver_evasion_control.cpp) [.h](../../../include/ai/behaviors/actor_driver_evasion_control.h) | Steers drivers away from slow hazards and sideways across faster hazards' paths |

### Records and declarations

| File | What it holds |
| --- | --- |
| [actor_behavior_slots.h](../../../include/ai/behaviors/actor_behavior_slots.h) | Each actor's behavior stack, requests, invitations and movement state |
| [slot_handler.h](../../../include/ai/behaviors/slot_handler.h) | Callbacks and shared actor records for choosing and running behaviors |
