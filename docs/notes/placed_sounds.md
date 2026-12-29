# Sound scenery

Sound scenery plays a loop at a position set by the scenario.
`sound_emitter_create` sets the shadowless mask `0x10000` and returns true.
`sound_emitter_place` copies the seven 32-bit values of `sound_overrides` in order.
They occupy the last `0x1c` bytes of each record, starting at `0x34` in the `0x50`-byte
placement and `0x12c` in the `0x148`-byte object.

`object_looping_sound_get_location` reads these properties for sound scenery when the loop
lacks explicit control. It always copies distance mode and height.

| Object offset | Property |
| --- | --- |
| `0x12c` | Distance mode in the first byte, point or column |
| `0x130` | Column height in world units |
| `0x134`, `0x138` | Minimum and maximum distance in world units, if positive |
| `0x13c`, `0x140` | Inner and outer cone angles in radians, if positive |
| `0x144` | Gain outside the cone in decibels, if negative |

A point uses the distance to the source. A column uses horizontal distance and puts
listeners below its base or above its top out of range. Even so, a loop with a position starts
only if a listener is within the maximum distance of the source itself, and the detail sounds
of a loop always use the distance to a point.

[sound_emitter.cpp](../../src/objects/sound_emitter.cpp) · [sound_emitter.h](../../include/objects/sound_emitter.h) · [sound_source_updates.cpp](../../src/sound/sound_source_updates.cpp)
