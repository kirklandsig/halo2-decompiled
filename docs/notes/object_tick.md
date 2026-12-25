# The object tick

`objects_system_create` reserves 2048 object headers, a megabyte for object data and 640
scenario names. Separate cluster partitions hold objects that collide and those that do not. At
map start the game clears the objects, names and partitions.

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

`objects_run_tick_updates` visits active, awake objects. Carriers go first so a rider can use
the carrier's new motion. New objects and items or projectiles on moving platforms can wait. The
pass after physics also puts carriers first and skips deferred objects.

`objects_finish_tick` handles deferred updates, skipping objects marked for deletion. It fires
[pending shots](weapons.md) before freeing marked objects and their children. Garbage collection
comes last.

Cluster changes affect activity separately. An object marked always active counts as inside.
Machines can decide for themselves. Client copies can activate with the cluster but escape the
usual deactivation or deletion when outside it.

[object_lifecycle.cpp](../../src/object_lifecycle.cpp)
