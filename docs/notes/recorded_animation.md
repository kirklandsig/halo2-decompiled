# Recorded animation playback

Playback spends a budget of ticks. Each ordinary event consumes its delay when due. Several
changes with zero delay can therefore take effect on the same tick.

The control layout and the event format have independent version numbers.
`recorded_animation_read_unit_control` clears the `0x7c`-byte control and sets
`requested_zoom_level` to `NONE`. It reads each field list up to the control version.
Control version 0 uses the
version 1 list. Version 2 adds trigger pull at `0x20`, version 3 adds the grenade index at `0xa`
and version 4 adds zoom at `0xc`. Those offsets are in the control. A field with no destination
still advances the stream cursor.

In event format 4, three pairs of angles follow the initial control. Each event starts
with `type_and_time`. Its low two bits select the delay and its upper six bits index the
handler table.

| Low bits | Delay in ticks | Header bytes |
| --- | --- | --- |
| 0 | 0 | 1 |
| 1 | 1 | 1 |
| 2 | Next byte | 2 |
| 3 | Next unsigned short | 3 |

`recorded_animation_apply_due_events` advances past the header before calling a handler.
For event formats 1 to 3, `recorded_animation_apply_legacy_events` reads a four-byte
header with separate type and tick fields. It leaves the cursor at the header for the
handler to advance. Without a handler, either decoder skips just the header.

Both loops stop at the type 1 end marker without consuming its delay or advancing the cursor.
They return false only when the remaining ticks exactly match that delay.

[recorded_animation_event_decoder.cpp](../../src/recorded_animation_event_decoder.cpp) · [recorded_animation_legacy_decoder.cpp](../../src/recorded_animation_legacy_decoder.cpp) · [recorded_animation_version_layouts.cpp](../../src/recorded_animation_version_layouts.cpp)
