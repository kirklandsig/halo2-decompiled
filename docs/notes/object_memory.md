# Object storage and debris

`object_memory_append` adds a cleared block and records its size and offset in the object. The
object itself can move. A zero size consumes no storage and gives offset -1. Look up the object
again before using the new offset.

## Building an object

`object_new_from_placement` takes a placement of `0xc4` bytes. It holds the position at `0x1c`,
forward and up at `0x28` and `0x34`, the two velocities at `0x40` and `0x4c` and scale at
`0x58`. The object's type supplies the initial allocation size. Several blocks follow.

| Size and offset pair in the object | Bytes requested |
| --- | --- |
| `0x114` | `0x34` per node for matrices |
| `0x118` | 10 per region |
| `0x11c` | 8 per attachment |
| `0x120` | 8 per damage region |
| `0x124` | `0x18` per tint set |
| `0x110`, `0x10c` | Each takes `0x20` per node when orientations are needed |
| `0x128` | `0x90` for animation when present |

The code looks up the object again after allocating the blocks and after the creation callback.
Success selects the variant, permutations and tint colours before updating the bounds and adding
the object to clusters. Physics, widgets and attachments follow. A failed creation releases the
object and returns `NONE`. A successful creation can return an index even if the game
immediately requests deletion.

Object flag bit 17 requests deletion on deactivation. The game saves that bit and can
suppress it while the object enters the clusters. The two placement masks differ at the
last check. Mask 2 spares any inactive object. Mask 4 spares one only if it lacks a cluster.

## Updates and cleanup

An object can stay awake even when its tick returns false. A pending update after physics keeps
it awake. An awake object attached during this tick skips the ordinary work and returns true. The
[header flag](object_tick.md) for a new attachment is `0x20`. The final pass clears it.

## Temporary debris

`garbage_create` requests garbage list membership. It sets mask `0x20000`, takes a deterministic
random sample and schedules `expiration_tick` after `(sample + 1) * 10` seconds. It then sets
mask `0x10000`. The expiry of one piece of debris and the pressure on the object pool are
separate tests.

Forced and ordinary script requests select levels 0 and 1 respectively. Otherwise level 3
starts with at most `0xcccc` bytes left or at most `0x66` free headers, including gaps. If
neither limit applies, 50 or more garbage objects trigger level 2.

`garbage_collection_must_go_on` always continues at levels below 2. Level 2 checks whether the
count exceeds 30. Higher levels compare space beyond the last allocation and header capacity
above the high water mark. Either shortage suffices.

| Test | Remaining bytes below | Remaining headers below |
| --- | --- | --- |
| Continue | `0x19999` | `0xcc` |
| Critical | `0x6666` | `0x33` |

[object_memory_and_update.cpp](../../src/object_memory_and_update.cpp) · [garbage.cpp](../../src/garbage.cpp) · [object_creation.cpp](../../src/object_creation.cpp) · [object_placement_data.h](../../include/object_placement_data.h) · [object_datum.h](../../include/object_datum.h) · [object_tag_definitions.h](../../include/object_tag_definitions.h)
