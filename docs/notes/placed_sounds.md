# Sound scenery

`sound_emitter_create` sets the shadowless mask `0x10000` and returns true.
`sound_emitter_place` copies seven words of `sound_overrides` in order. They start at `0x34` in
the placement and `0x12c` in the object. They fill the ends of the two records, of sizes `0x50`
and `0x148`.

`object_looping_sound_get_location` reads these properties for sound scenery when the loop
lacks explicit control. It always copies distance mode and height.

| Object offset | Property |
| --- | --- |
| `0x12c` | Distance mode in the first byte |
| `0x130` | Height |
| `0x134`, `0x138` | Minimum and maximum distance, if positive |
| `0x13c`, `0x140` | Inner and outer cone angles, if positive |
| `0x144` | Gain outside the cone, if negative |

[sound_emitter.cpp](../../src/sound_emitter.cpp) · [sound_emitter.h](../../include/sound_emitter.h) · [sound_source_updates.cpp](../../src/sound_source_updates.cpp)
