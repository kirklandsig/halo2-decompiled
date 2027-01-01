# Swarms and flocks: many small creatures moving together

A creature is a small moving thing with an object type of its own. This folder moves creatures in two ways. A swarm is a
chain of creatures led by one actor, the mind behind a character. It has one memory, one target and one behavior at a
time. A flock has no leader. The level places it, and each member steers by its neighbors, by the edges of its space and
by what disturbs it.

## How it works

**Swarms**

1. [`swarm_create_from_placement`](swarm_placement.cpp) creates the creatures at a starting location of a squad. An
   effect can also throw a swarm into the world ([`swarm_request_effect_spawn`](swarm_spawn_request.cpp)). It needs one
   of five slots. [`swarm_leader_attach`](swarm.cpp) puts the actor in charge.
2. [`actor_behavior_swarm_choose`](swarm_behaviors.cpp) decides for the whole swarm. In the order of importance: follow
   a script, scatter after losses, keep a distance while an ally fights the same target close by, attack, hold a
   position.
3. [`swarm_update`](swarm_update.cpp) carries this out on the actor's turn if the swarm index is nonzero. It steers every creature
   ([`swarm_creature_update_steering`](swarm_creature_steering.cpp)), adds some wandering and then hands each its
   movement.
4. Each death raises the count that makes the swarm scatter ([`swarm_on_creature_death`](swarm_creature_death.cpp)).
   More than two seconds without a death clear it.
5. The swarm can bring dead allies back. [`actor_behavior_swarm_claim_body_trigger`](swarm_behaviors.cpp) sends one free
   creature to a body. The creature attaches itself, and when its animation ends
   [`swarm_creature_convert_parent_unit`](swarm_update.cpp) revives the body, tries to give it an actor and removes the
   creature.

**Flocks**

1. [`flock_create_for_current_bsp`](scenario_flocks.cpp) creates the flocks of the loaded part of the level.
2. [`flock_update`](flock_update.cpp) spawns members up to the flock's limit while the flock is active, steers them and
   marks those inactive for more than three seconds for removal on the next pass.
3. [`flock_member_update_steering`](flock_steering.cpp) adds up what pulls at a member. It starts with the member's
   heading, then adds wandering, edges, players and disturbances such as an explosion.
   With neighbors, what strength is left goes to spacing, the common heading and the middle of the group.
   Without neighbors it can turn toward the nearest member in view. A destination comes last.

## Where to start

- [swarm_behaviors.cpp](swarm_behaviors.cpp) shows when a swarm attacks, waits or scatters.
- [swarm_creature_steering.cpp](swarm_creature_steering.cpp) shows what one creature does with the order of its swarm.
- [flock_steering.cpp](flock_steering.cpp) shows how a flock stays together.
- [Creature death](../../../docs/notes/creature_death.md) follows the news of a death to the swarm or the flock.
- [behaviors](../behaviors/README.md) explains how any actor chooses a behavior. The creature as an object is in
  [creature_object_type.cpp](../../characters/creature_object_type.cpp).

## The files

### Swarms and their creatures

| File | What it holds |
| --- | --- |
| [swarm.cpp](swarm.cpp) [.h](../../../include/ai/swarms/swarm.h) | Creates and deletes swarms, puts leaders in charge and hands creatures their movement |
| [swarm_update.cpp](swarm_update.cpp) [.h](../../../include/ai/swarms/swarm_update.h) | Runs a swarm's tick and lets a creature revive a dead body |
| [swarm_behaviors.cpp](swarm_behaviors.cpp) [.h](../../../include/ai/swarms/swarm_behaviors.h) | Chooses when swarms attack, hold back, scatter or send creatures to revive allies |
| [swarm_perception.cpp](swarm_perception.cpp) [.h](../../../include/ai/swarms/swarm_perception.h) | Chooses the creature that looks and listens for a swarm, and the one that an observer tracks |
| [swarm_creature_steering.cpp](swarm_creature_steering.cpp) [.h](../../../include/ai/swarms/swarm_creature_steering.h) | Directs individual creatures to gather, attack, retreat, claim bodies or follow scripts |
| [swarm_creature_motion.cpp](swarm_creature_motion.cpp) [.h](../../../include/ai/swarms/swarm_creature_motion.h) | Directs leaps, wandering and scripted movement and updates the swarm's center and motion |
| [swarm_body_attachment.cpp](swarm_body_attachment.cpp) [.h](../../../include/ai/swarms/swarm_body_attachment.h) | Positions a creature on a dead body and requests its takeover animation |
| [actor_swarm_conversion.cpp](actor_swarm_conversion.cpp) [.h](../../../include/ai/swarms/actor_swarm_conversion.h) | Revives a captured unit and assigns it a new actor |
| [creature_controller_events.cpp](creature_controller_events.cpp) [.h](../../../include/ai/swarms/creature_controller_events.h) | Notifies swarms and flocks when their creatures die or disappear |
| [swarm_creature_death.cpp](swarm_creature_death.cpp) [.h](../../../include/ai/swarms/swarm_creature_death.h) | Counts losses toward scattering and reports damage to the swarm leader |
| [swarm_garbage_collection.cpp](swarm_garbage_collection.cpp) [.h](../../../include/ai/swarms/swarm_garbage_collection.h) | Removes leaderless swarms and those whose sleeping leaders have a recorded deactivation time |

### Spawning swarms

| File | What it holds |
| --- | --- |
| [swarm_placement.cpp](swarm_placement.cpp) [.h](../../../include/ai/swarms/swarm_placement.h) | Populates a swarm at a squad starting location and discards empty swarms |
| [swarm_creature_spawn.cpp](swarm_creature_spawn.cpp) [.h](../../../include/ai/swarms/swarm_creature_spawn.h) | Creates a swarm member with its starting position, facing and launch speed |
| [swarm_add_creature.cpp](swarm_add_creature.cpp) [.h](../../../include/ai/swarms/swarm_add_creature.h) | Puts a creature at the front of a swarm's chain and gives it the swarm's actor |
| [swarm_spawn_request.cpp](swarm_spawn_request.cpp) [.h](../../../include/ai/swarms/swarm_spawn_request.h) | Starts an effect's swarm spawn when a slot is available |
| [swarm_spawn_slot_setup.cpp](swarm_spawn_slot_setup.cpp) [.h](../../../include/ai/swarms/swarm_spawn_slot_setup.h) | Wakes the swarm's leader and requests three creatures for an effect of at most one tick, one for a longer effect |
| [swarm_spawn_transform.cpp](swarm_spawn_transform.cpp) [.h](../../../include/ai/swarms/swarm_spawn_transform.h) | Finds where a creature appears and faces when an effect spawns it |
| [swarm_spawn_velocity.cpp](swarm_spawn_velocity.cpp) [.h](../../../include/ai/swarms/swarm_spawn_velocity.h) | Launches a creature forward within the speed limits set by its spawning effect |

### Flocks

| File | What it holds |
| --- | --- |
| [scenario_flocks.cpp](scenario_flocks.cpp) [.h](../../../include/ai/swarms/scenario_flocks.h) | Creates creature flocks, tracks nearby players and steers members away from boundaries |
| [flock_iteration.cpp](flock_iteration.cpp) [.h](../../../include/ai/swarms/flock_iteration.h) | Updates each flock in turn while AI is active |
| [flock_update.cpp](flock_update.cpp) [.h](../../../include/ai/swarms/flock_update.h) | Times spawns, updates steering, counts inactive ticks and requests deletion of marked members |
| [flock_spawning.cpp](flock_spawning.cpp) [.h](../../../include/ai/swarms/flock_spawning.h) | Chooses a spawn point, creates a flock member and assigns a destination when available |
| [flock_steering.cpp](flock_steering.cpp) [.h](../../../include/ai/swarms/flock_steering.h) | Steers creatures toward flockmates and destinations while avoiding threats and boundaries |
| [flock_avoidance.cpp](flock_avoidance.cpp) [.h](../../../include/ai/swarms/flock_avoidance.h) | Steers flock members away from players, explosions and recent deaths |
| [flock_cleanup.cpp](flock_cleanup.cpp) [.h](../../../include/ai/swarms/flock_cleanup.h) | Requests the deletion of flock members when a map or a section of it unloads |
