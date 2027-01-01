# The object tick

`objects_system_create` reserves 2048 object headers, a megabyte for object data and an
array of object indices for 640 scenario names. A tick is one step of the simulation.
The map divides space into clusters.
Each cluster has separate lists for objects that collide and those that do not. At map
start the game clears the object headers, the index array and both sets of lists.

## Reading the header flags

| Mask | Meaning during a tick |
| --- | --- |
| 1 | Active |
| 2 | Awake |
| 4 | Needs another update after physics |
| 8 | Wait for the end of the tick |
| `0x10` | Marked for deletion |
| `0x20` | Attached to a parent this tick |
| `0x40` | Entered in the map clusters |
| `0x80` | Attached to a parent |

Before physics, `objects_run_tick_updates` visits active, awake objects, skipping those
with mask 8. The [update](../../src/objects/object_memory_and_update.cpp) visits the object's
children unless the object was attached this tick.
An awake child can therefore update even when inactive.
Moving platforms go first. If a platform has mask 4 and lacks mask 8
after its update, it searches for up to 1024 units, items and projectiles whose bounding
spheres touch or overlap its own.

The platform skips inactive objects, deferred objects and those marked for deletion.
The first platform to claim an object wakes it and its parents. Items and projectiles
also get a request for an update after physics and wait until `objects_finish_tick`.
Units include bipeds and vehicles. Items include weapons, equipment and garbage.
New objects also start with mask 8.

After physics `objects_update_after_physics` selects objects with mask 4 and skips
deferred objects. Each update visits all children regardless of their flags.
It updates each platform and samples its motion before visiting the
other objects. Two consecutive samples give the change in pose that riders can use.
Then the game fires [pending shots](weapons.md).

`objects_finish_tick` clears mask `0x20` on each header it visits. It runs deferred
updates only for active, awake objects that are not marked for deletion. It clears
mask 8, runs the usual pre-physics update and then, if mask 4 is set, runs the
post-physics update.

It fires pending shots again before freeing marked objects and their children. A
distributed client first detaches children that have their own replication entities.
The host decides when to delete them. Garbage collection comes last.

## Which objects become active

Before `objects_run_tick_updates`, `game_clusters_update` builds the active set from
clusters visible to players, clusters with awake actors and clusters visible from the
game's focus. A change in this set makes `objects_update_active_clusters` recheck every
object with mask `0x40`. An object marked always active counts as inside.
Machines can supply their own cluster visibility test. Otherwise the game tests the
cluster in the object header.

An object inside the active set can activate if it has a cluster and no parent.
Outside the set, this check leaves client copies alone. For other active objects it
requests deletion if the object has the delete-on-deactivation flag. Otherwise it
makes the object inactive.

[game_loop.cpp](../../src/main/game_loop.cpp) · [moving_platforms.cpp](../../src/objects/moving_platforms.cpp) · [object_lifecycle.cpp](../../src/objects/object_lifecycle.cpp)
