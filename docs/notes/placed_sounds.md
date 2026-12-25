# Sound scenery

`sound_emitter_create` sets the shadowless mask `0x10000` and returns true.
`sound_emitter_place` copies seven words of `sound_overrides` in order. They start at `0x34` in
the placement and `0x12c` in the object. They fill the ends of the two records, of sizes `0x50`
and `0x148`.

The copy alone does not show what the words mean. Follow `object_looping_sound_get_location` to
see the same bytes as sound properties.

| Object offset | Property |
| --- | --- |
| `0x12c` | Distance mode in the first byte |
| `0x130` | Height |
| `0x134`, `0x138` | Minimum and maximum distance |
| `0x13c`, `0x140` | Inner and outer cone angles |
| `0x144` | Gain outside the cone |

[sound_emitter.cpp](../../src/sound_emitter.cpp) · [sound_emitter.h](../../include/sound_emitter.h) · [sound_source_updates.cpp](../../src/sound_source_updates.cpp)
