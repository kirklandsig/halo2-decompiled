# Sound scenery

Sound scenery plays a loop at a position set by the scenario.
`sound_emitter_create` sets the shadowless mask `0x10000` and returns true.
`sound_emitter_place` copies the seven 32-bit values of `sound_overrides` in order.
They occupy the last `0x1c` bytes of each record, starting at `0x34` in the `0x50`-byte
placement and `0x12c` in the `0x148`-byte object.

[`object_looping_sound_get_location`](../../src/sound/sound_source_updates.cpp) reads these
properties unless the game starts and stops the loop directly (explicit control). It copies the
distance mode and height. Each other value overrides the sound's own setting only if
it passes the test in the table.

| Object offset | Property |
| --- | --- |
| `0x12c` | Distance mode in the first byte, point or column |
| `0x130` | Column height in world units |
| `0x134`, `0x138` | Minimum and maximum distance in world units, if positive |
| `0x13c`, `0x140` | Inner and outer cone angles in radians, if positive |
| `0x144` | Gain outside the cone in decibels, if negative |

For a point in the world, [`sound_source_get_listener_distance`](../../src/sound/sound_playback.cpp)
returns the squared distance. A column extends upward from its base by the given height.
It uses squared horizontal distance and puts listeners below its base or above its top out of range.

For an active positional loop with a known position,
[`object_looping_sound_update`](../../src/sound/object_looping_sound_playback.cpp)
calls [`sound_has_listener_in_range`](../../src/sound/sound_spatialization.cpp) even after the loop starts.
It checks straight distance to the source. A listener near the top of a column can
therefore be too far from its base to start the loop. The occasional
[detail sounds](sound_tracks.md#detail-sounds) of a loop always use point distance.

[sound_emitter.cpp](../../src/objects/sound_emitter.cpp) · [sound_emitter.h](../../include/objects/sound_emitter.h) · [How the port places the sound](../../port/sound/docs/mixing.md#placed-sounds)
