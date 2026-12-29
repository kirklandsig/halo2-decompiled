// @flags /O2 /Ob1 /Gr /arch:SSE
/* Decodes recorded animations in versions 1 to 3. Timed events update the unit's initial controls.
   A single turn can change facing, aim and look together. recorded_animation_legacy_fields.cpp
   reads the event data. */

#include "base_definitions.h"
#include "unit_recording_playback.h"
#include "recorded_animation_legacy_fields.h"
#include "recorded_animation_version_layouts.h"

enum
{
	_recorded_animation_legacy_event_end = 1,
	k_recorded_animation_legacy_event_type_count = 24
};

// recorded_animation_event_decoder.cpp defines both types. The control view is another view of
// s_unit_control_input. The event readers take that type, so the table below casts each of them.
struct s_recorded_animation_directions;
struct s_playback_unit_control_view;

typedef void (__stdcall *legacy_event_handler)(s_playback_unit_control_view *,
	s_recorded_animation_legacy_header const *, byte const **);

// Types 0, 7 and 8 consume only the header. Type 1 is the end marker.
// Types 12 through 15 share a vector reader, and types 17 through 23 share an angle reader.
legacy_event_handler const g_recorded_animation_legacy_handlers_table[k_recorded_animation_legacy_event_type_count] =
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
// absolute directions, so the decoder needs no running angles in directions.
// @retail 0x29f3e0
void __stdcall recorded_animation_read_legacy_state(s_recorded_animation_directions *directions,
	s_playback_unit_control_view *control, byte const **cursor, byte control_version)
{
	recorded_animation_read_unit_control(control, cursor, control_version);
}

// Applies due events and returns true if playback continues.
// unconsumed_ticks holds the elapsed ticks that no event has used yet. Each applied event's delay is
// subtracted from it. Each handler advances the cursor from the header past the whole event.
// The cursor stays on the end marker. Returns false only when unconsumed_ticks equals the marker's
// delay. A larger value returns true.
// @retail 0x29f400
bool __stdcall recorded_animation_apply_legacy_events(s_recorded_animation_directions *directions,
	s_playback_unit_control_view *control, long *unconsumed_ticks, byte const **cursor)
{
	s_recorded_animation_legacy_header const *event = (s_recorded_animation_legacy_header const *)*cursor;
	while (*unconsumed_ticks >= event->ticks)
	{
		if (event->type == _recorded_animation_legacy_event_end)
			break;
		legacy_event_handler handler = g_recorded_animation_legacy_handlers_table[event->type];
		if (handler)
			handler(control, event, cursor);
		else
			*cursor = (byte const *)(event + 1);
		*unconsumed_ticks -= event->ticks;
		event = (s_recorded_animation_legacy_header const *)*cursor;
	}
	bool result = event->type != _recorded_animation_legacy_event_end || *unconsumed_ticks != event->ticks;
	return result;
}

// The two functions for the older format. g_recorded_animation_current_version has those for the current one.
extern s_recorded_animation_version const g_recorded_animation_legacy_version =
{
	recorded_animation_read_legacy_state,
	recorded_animation_apply_legacy_events
};
