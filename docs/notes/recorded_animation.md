# Recorded animation playback

A recording drives a unit by replaying changes to its controls. Playback starts with zero
ticks in `unconsumed_ticks`. This counts the elapsed ticks that earlier events have
not used. An event is due when the count reaches its delay since the previous event.
Each ordinary event subtracts its delay from the count. Several
changes with zero delay can therefore take effect on the same tick.

`recorded_animation_update` decrements `remaining_ticks`, the countdown from the recorded
duration, before calling the decoder. The decoder spends `unconsumed_ticks`. After the call
the game adds one to that budget and applies the controls, even on the last tick.
`recorded_animation_get_frames` uses `remaining_ticks` to report the time left.
Playback ends when the decoder returns false, a script stops it or the unit disappears.
The update frees the record at once for a missing unit. Otherwise the next update
frees it unless the same unit has reused it.

The control layout and the event format have independent version numbers.
`recorded_animation_read_unit_control` clears the `0x7c`-byte control and sets
`magnification_step` to `NONE` for no zoom. It reads each field list up to the control version.
Control version 0 uses the version 1 list. Version 2 adds the main trigger pull at `0x20`,
version 3 adds the grenade index at `0xa` and version 4 adds zoom at `0xc`. Those offsets
are in the control. A field with no destination
still advances the stream cursor.

In event format 4, the initial control is followed by yaw and pitch for facing, aiming
and looking, in that order. Each angle is a signed short in thousandths of a half turn.
Each event starts with `type_and_time`. Its low two bits select the delay and its upper
six bits give the event type, an index into a table of 24 entries. Types 0 and 1
have no handler.

| Low bits | Delay in ticks | Header bytes |
| --- | --- | --- |
| 0 | 0 | 1 |
| 1 | 1 | 1 |
| 2 | Next byte | 2 |
| 3 | Next unsigned short | 3 |

`recorded_animation_apply_due_events` advances past the header before calling a handler.
For event formats 1 to 3, `recorded_animation_apply_legacy_events` reads a four-byte
header with a 16-bit type followed by an unsigned 16-bit delay in ticks. It leaves
the cursor at the header for the
handler to advance. For type 0 in either format and types 7 and 8 in the older formats,
the decoder skips just the header and subtracts the delay.

Both loops stop at the type 1 end marker without consuming its delay or advancing the cursor.
They return false only when `unconsumed_ticks` exactly matches that delay. A larger
budget returns true.

[scenario_unit_playback.cpp](../../src/characters/scenario_unit_playback.cpp) · [unit_control_input.h](../../include/characters/unit_control_input.h) · [recorded_animation_event_decoder.cpp](../../src/characters/recorded_animation_event_decoder.cpp) · [recorded_animation_legacy_decoder.cpp](../../src/characters/recorded_animation_legacy_decoder.cpp) · [recorded_animation_version_layouts.cpp](../../src/characters/recorded_animation_version_layouts.cpp)
