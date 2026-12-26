# The object tick

`objects_system_create` reserves 2048 object headers, a megabyte for object data and an
array of object indices for 640 scenario names. Separate cluster partitions hold objects
that collide and those that do not. At map start the game clears the objects, the index
array and the partitions.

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

`objects_run_tick_updates` visits active, awake objects before physics, skipping those
with mask 8. Moving platforms go first. A platform that needs another update marks the
objects it carries and defers items and projectiles until `objects_finish_tick`. New
objects also start with mask 8.

After physics the game visits objects with mask 4 and skips deferred objects. It records
carrier motion before updating riders. Then it fires [pending shots](weapons.md).

`objects_finish_tick` handles deferred updates, skipping objects marked for deletion. It fires
pending shots again before freeing marked objects and their children. Garbage collection comes
last.

Cluster changes affect activity separately. An object marked always active counts as inside.
Machines can supply their own cluster visibility test. Client copies can activate with
the cluster but escape the usual deactivation or deletion when outside it.

[game_loop.cpp](../../src/game_loop.cpp) · [moving_platforms.cpp](../../src/moving_platforms.cpp) · [object_lifecycle.cpp](../../src/object_lifecycle.cpp)
