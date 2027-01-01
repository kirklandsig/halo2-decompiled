# Object storage and debris

`object_memory_append` adds a cleared block to an object. It records the size in bytes and
the offset from the start of the object. A zero size consumes no storage and gives offset -1.
If allocation fails, the function returns false. On success, look up the object again before
using the offset. The object may have moved.

## Building an object

`object_new_from_placement` takes a placement of `0xc4` bytes. It holds the position at `0x1c`,
forward and up at `0x28` and `0x34`, linear velocity at `0x40`, angular velocity at `0x4c`
and scale at `0x58`. Linear velocity uses world units per second and angular velocity uses
radians per second.

The object's type supplies the initial allocation size. The table gives the requested block
sizes. The game reserves space for at least one model node and one region, even without a
model. If the render model has more nodes, [the port](../../include/objects/drawn_node_count.h)
uses the larger count. Each nonempty orientation block also reserves 15 bytes for 16-byte alignment.

| Size and offset pair in the object | Bytes requested |
| --- | --- |
| `0x114` | `0x34` per node for matrices |
| `0x118` | 10 per region |
| `0x11c` | 8 per attachment |
| `0x120` | 8 per damage region |
| `0x124` | `0x18` per tint set |
| `0x110`, `0x10c` | Each takes `0x20` per node when orientations are needed |
| `0x128` | `0x90` for animation when present |

The game reserves animation storage if a trial run can initialize the model's animation
graph. It then reserves both orientation arrays unless the object is a projectile, scenery,
sound scenery or a device. A device can opt in with mask 4 in the device flags at `0xbc` in its
definition.

The code looks up the object again after allocating the blocks and after running the creation
callbacks. The callbacks run from the base type upwards and stop at the first failure.

On success the game selects the model variant, the visible version of each region and the
tint colors. It updates the nodes and bounds. If a map structure is loaded, it adds the
object to clusters, the spatial divisions of the map. The first valid cluster can trigger
physics attachment. The game then adds any physics component to the world, creates widgets
(antennas, cloth and liquids) except for projectiles and starts attachments.

Failure returns `NONE`. The game frees any object it allocated. If a creation callback fails,
the removal callbacks run first. A successful creation can return an index even if the game
immediately requests deletion.

Object flag bit 17 requests deletion on deactivation. The game saves that bit and clears
it during placement if either mask 2 or mask 4 is set in the placement flags. It restores
the bit before the final check.

If the bit is set, the object is inactive and objects are connected to the map, the game
requests deletion. Mask 2 spares any inactive object. Mask 4 spares one only if it lacks
a cluster.

## Updates and cleanup

`object_tick_before_physics` skips the ordinary work and returns true for an awake object
attached to a parent this tick ([header flag](object_tick.md#reading-the-header-flags) `0x20`).
A child that returns true keeps its parent awake.

For other awake objects the tick first clears the request for an update after physics.
If a request is pending again at the end, the object stays awake even when the tick
returns false.

## Dead bodies and cleanup

[`unit_on_death`](../../src/characters/unit_object_type.cpp) asks to put the body on the garbage list.
Ten seconds is the earliest the collector can remove it. It can stay much longer.

`active_garbage_count` counts all active objects on the list. [`objects_system_begin_map`](../../src/objects/object_lifecycle.cpp)
clears it. [`object_garbage_update`](../../src/objects/object_base_type.cpp) adjusts it as objects join or leave
the list. Exempt objects stay off the list. In [object_attachment.cpp](../../src/objects/object_attachment.cpp),
`object_make_active`, `object_make_inactive` and `objects_leave_structure_bsp` adjust it as activity changes
or a section of the map unloads.

[`objects_collect_garbage`](../../src/objects/object_memory_and_update.cpp) tries the oldest entries first.
`garbage_delete_next_object` skips objects whose deadline is after the current tick.

## Temporary debris

[`garbage_create`](../../src/objects/garbage.cpp) requests cleanup, marks debris for deletion on
deactivation and disables shadows. It sets `expiration_tick` 10 to 20 seconds ahead, but nothing
reads that field. Even on a script request the collector tests `garbage_time`.
The list request adds no delay. It sets the deadline to the current tick or keeps an
existing later deadline. If the debris starts an [item update](../../src/weapons/items.cpp)
moving and is on the garbage list, the update puts the deadline at least 15 seconds ahead.

## When the collector runs

Forced and ordinary script requests select levels 0 and 1 respectively. Only a forced
request lets the collector delete objects a player might see. Otherwise level 3
starts with at most `0xcccc` bytes beyond the last allocation or at most `0x66` free object
headers. The header count includes gaps. If neither limit applies, 50 or more active
objects on the garbage list trigger level 2. All object types share [2,048 slots](../../include/objects/object_lifecycle.h).
[Effects and particles](../../src/effects/README.md#how-it-works) have separate pools.

`garbage_collection_must_go_on` returns true at levels 0 and 1. Level 2 continues while
the active count exceeds 30. Level 3 checks the space beyond the last allocation and the
unused header slots above the highest occupied slot. Either shortage suffices.
At level 3 the collector can move surviving objects to close gaps in memory.
Only a critical shortage lets it remove swarms and other characters.

| Test | Remaining bytes below | Remaining headers below |
| --- | --- | --- |
| Continue | `0x19999` | `0xcc` |
| Critical | `0x6666` | `0x33` |

[object_memory_and_update.cpp](../../src/objects/object_memory_and_update.cpp) · [garbage.cpp](../../src/objects/garbage.cpp) · [object_creation.cpp](../../src/objects/object_creation.cpp) · [object_placement_data.h](../../include/objects/object_placement_data.h) · [object_datum.h](../../include/objects/object_datum.h) · [object_tag_definitions.h](../../include/objects/object_tag_definitions.h)
