// @flags /O2 /Ob1 /Gr /arch:SSE
/* Decodes recorded animations in versions 1 to 3. Timed events update the unit's initial controls.
   A single turn can change facing, aim and look together. recorded_animation_legacy_fields.cpp
   reads the event data. */

#include "base_definitions.h"
#include "unit_recording_playback.h"

struct s_recorded_animation_directions;
struct playback_unit_control_view;

/* The start of an event: its type and its delay in ticks after the event before it. */
struct s_recorded_animation_legacy_header
{
    short type;
    unsigned short ticks;
};

void __stdcall recorded_animation_on_legacy_stance(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_legacy_aiming(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_legacy_flags(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_legacy_primary(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_legacy_secondary(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_legacy_movement(byte *dest, real *src, byte **cursor);
void __stdcall recorded_animation_on_facing_vector(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_aim_vector(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_look_vector(byte *dest, byte *src, byte **cursor);
void __stdcall recorded_animation_on_shared_angles(byte *dest, word *src, byte **cursor);
void __stdcall recorded_animation_on_shared_vector(byte *dest, word *src, byte **cursor);

void recorded_animation_read_unit_control(playback_unit_control_view *control,
    byte const **cursor, byte version);

typedef void (__stdcall *legacy_event_handler)(playback_unit_control_view *,
    s_recorded_animation_legacy_header const *, byte const **);

// The handlers by event type. Type 1 marks the end of the recording.
legacy_event_handler const g_recorded_animation_legacy_handlers_table[24] =
{
    NULL,
    NULL,
    (legacy_event_handler)recorded_animation_on_legacy_stance,
    (legacy_event_handler)recorded_animation_on_legacy_aiming,
    (legacy_event_handler)recorded_animation_on_legacy_flags,
    (legacy_event_handler)recorded_animation_on_legacy_primary,
    (legacy_event_handler)recorded_animation_on_legacy_movement,
    NULL,
    NULL,
    (legacy_event_handler)recorded_animation_on_facing_vector,
    (legacy_event_handler)recorded_animation_on_aim_vector,
    (legacy_event_handler)recorded_animation_on_look_vector,
    (legacy_event_handler)recorded_animation_on_shared_vector,
    (legacy_event_handler)recorded_animation_on_shared_vector,
    (legacy_event_handler)recorded_animation_on_shared_vector,
    (legacy_event_handler)recorded_animation_on_shared_vector,
    (legacy_event_handler)recorded_animation_on_legacy_secondary,
    (legacy_event_handler)recorded_animation_on_shared_angles,
    (legacy_event_handler)recorded_animation_on_shared_angles,
    (legacy_event_handler)recorded_animation_on_shared_angles,
    (legacy_event_handler)recorded_animation_on_shared_angles,
    (legacy_event_handler)recorded_animation_on_shared_angles,
    (legacy_event_handler)recorded_animation_on_shared_angles,
    (legacy_event_handler)recorded_animation_on_shared_angles
};

// Reads the initial controls using the separate control layout version. Legacy turns specify
// absolute directions, so the decoder needs no running angles in controller.
// @retail 0x29f3e0
void __stdcall recorded_animation_read_legacy_state(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, byte const **cursor, byte version)
{
    recorded_animation_read_unit_control(control, cursor, version);
}

// Applies due events and subtracts their delays from the remaining ticks. Events without a handler
// consume only their header. The cursor stays on the end marker. The result is false only
// when the remaining ticks equal the marker's delay. A larger value returns true.
// @retail 0x29f400
bool __stdcall recorded_animation_apply_legacy_events(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, long *remaining_ticks, byte const **cursor)
{
    s_recorded_animation_legacy_header const *event = (s_recorded_animation_legacy_header const *)*cursor;
    while (*remaining_ticks >= event->ticks)
    {
        if (event->type == 1)
            break;
        legacy_event_handler handler = g_recorded_animation_legacy_handlers_table[event->type];
        if (handler)
            handler(control, event, cursor);
        else
            *cursor = (byte const *)(event + 1);
        *remaining_ticks -= event->ticks;
        event = (s_recorded_animation_legacy_header const *)*cursor;
    }
    bool result = event->type != 1 || *remaining_ticks != event->ticks;
    return result;
}

// The two functions for the older format. g_recorded_animation_current_version has those for the current one.
extern s_recorded_animation_version const g_recorded_animation_legacy_version =
{
    recorded_animation_read_legacy_state,
    recorded_animation_apply_legacy_events
};
