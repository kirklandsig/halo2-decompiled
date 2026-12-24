// @flags /O2 /Ob1 /Gr /arch:SSE
/* Legacy recorded animation streams. The readers of the single fields are in
   recorded_animation_legacy_fields.cpp. */
#include "base_definitions.h"
#include "unit_recording_playback.h"

struct s_recorded_animation_directions;
struct playback_unit_control_view;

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

// Reads the initial unit controls for a legacy recording and leaves the direction controllers untouched.
// @retail 0x29f3e0
void __stdcall recorded_animation_read_legacy_state(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, byte const **cursor, byte version)
{
    recorded_animation_read_unit_control(control, cursor, version);
}

// Applies due legacy events, skips unused headers and returns false at the exact tick of the end marker.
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

// Retail's legacy codec pair; the newer format's pair is at g_recorded_animation_current_version.
extern s_recorded_animation_version const g_recorded_animation_legacy_version =
{
    recorded_animation_read_legacy_state,
    recorded_animation_apply_legacy_events
};
