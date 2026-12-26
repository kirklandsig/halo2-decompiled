// @flags /O2 /Gr /arch:SSE
/* Reads the events of recordings in the older formats, versions 1 to 3, into the unit's controls.
   Each event starts with a four-byte header giving the type and delay. Each reader updates the controls and
   advances past the whole event. A turn can supply a vector or a pair of angles for several directions.
   recorded_animation_legacy_decoder.cpp selects the reader. */

#include "base_definitions.h"
#include "unit_control_input.h"
#include <math.h>
#include "recorded_animation_legacy_fields.h"

#define k_recorded_animation_legacy_movement_event_size 12
#define k_recorded_animation_legacy_angles_event_size 12
#define k_recorded_animation_legacy_vector_event_size 16

enum e_recorded_animation_legacy_shared_event
{
	_legacy_event_vector_facing_and_aim = 0xc,
	_legacy_event_vector_facing_and_look = 0xd,
	_legacy_event_vector_aim_and_look = 0xe,
	_legacy_event_angles_facing_and_aim = 0x13,
	_legacy_event_angles_facing_and_look = 0x14,
	_legacy_event_angles_aim_and_look = 0x15
};

// Sets the unit stance identifier from the signed byte in a six-byte legacy event.
// @retail 0x29f180
void __stdcall recorded_animation_on_legacy_stance(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor)
{
	control->stance_name = event->stance;
	*cursor += (long)sizeof(s_recorded_animation_short_event);
}

// Sets the aiming mode from the signed byte in a six-byte legacy event.
// @retail 0x29f1a0
void __stdcall recorded_animation_on_legacy_aiming(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor)
{
	control->aiming_mode = event->aiming_mode;
	*cursor += (long)sizeof(s_recorded_animation_short_event);
}

// Replaces the unit control flags with the 16 bits of the event; the upper 16 become 0.
// @retail 0x29f1c0
void __stdcall recorded_animation_on_legacy_flags(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor)
{
	control->buttons = event->control_flags;
	*cursor += (long)sizeof(s_recorded_animation_short_event);
}

// Reads the requested primary weapon slot from a six-byte legacy event.
// @retail 0x29f1e0
void __stdcall recorded_animation_on_legacy_primary(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor)
{
	control->weapons.primary_index = event->weapon_slot;
	*cursor += (long)sizeof(s_recorded_animation_short_event);
}

// Reads the requested secondary weapon slot from a six-byte legacy event.
// @retail 0x29f200
void __stdcall recorded_animation_on_legacy_secondary(
	s_unit_control_input *control, s_recorded_animation_short_event const *event, byte **cursor)
{
	control->weapons.secondary_index = event->weapon_slot;
	*cursor += (long)sizeof(s_recorded_animation_short_event);
}

/* A direction as an event stores it, copied whole into the controls. */
struct vec3
{
	real x;
	real y;
	real z;
};

static inline void copy_vec3(vec3 *destination, const vec3 *source)
{
	*destination = *source;
}

// Reads horizontal movement from a legacy event and clears the vertical component.
// The header occupies event[0].
// @retail 0x29f220
void __stdcall recorded_animation_on_legacy_movement(s_unit_control_input *control, real *event, byte **cursor)
{
	control->throttle.i = event[1];
	control->throttle.j = event[2];
	control->throttle.k = 0.0f;
	*cursor += k_recorded_animation_legacy_movement_event_size;
}

// Copies the three components of a legacy facing vector into the unit controls.
// @retail 0x29f250
void __stdcall recorded_animation_on_facing_vector(s_unit_control_input *control, byte *event, byte **cursor)
{
	copy_vec3((vec3 *)&control->desired_heading,
		(vec3 *)(event + (long)sizeof(s_recorded_animation_legacy_header)));
	*cursor += k_recorded_animation_legacy_vector_event_size;
}

// Copies the three components of a legacy aiming vector into the unit controls.
// @retail 0x29f280
void __stdcall recorded_animation_on_aim_vector(s_unit_control_input *control, byte *event, byte **cursor)
{
	copy_vec3((vec3 *)&control->target_direction,
		(vec3 *)(event + (long)sizeof(s_recorded_animation_legacy_header)));
	*cursor += k_recorded_animation_legacy_vector_event_size;
}

// Copies the three components of a legacy look vector into the unit controls.
// @retail 0x29f2b0
void __stdcall recorded_animation_on_look_vector(s_unit_control_input *control, byte *event, byte **cursor)
{
	copy_vec3((vec3 *)&control->head_direction,
		(vec3 *)(event + (long)sizeof(s_recorded_animation_legacy_header)));
	*cursor += k_recorded_animation_legacy_vector_event_size;
}

// Turns a yaw and a pitch, in radians, into a vector and copies it to the facing, aim and look directions.
// The header takes up event_reals[0], followed by yaw and pitch.
// Type 0x15 leaves out facing, 0x14 aim and 0x13 look. The other types sent here set all three.
// @retail 0x29f2e0
void __stdcall recorded_animation_on_shared_angles(
	s_unit_control_input *control, s_recorded_animation_legacy_header const *event, byte **cursor)
{
	real *event_reals = (real *)event;
	real cos_pitch = (real)cos(event_reals[2]);
	vec3 direction;
	direction.x = (real)cos(event_reals[1]) * cos_pitch;
	direction.y = (real)sin(event_reals[1]) * cos_pitch;
	direction.z = (real)sin(event_reals[2]);
	if (event->type_word != _legacy_event_angles_aim_and_look)
	{
		copy_vec3((vec3 *)&control->desired_heading, &direction);
	}
	if (event->type_word != _legacy_event_angles_facing_and_look)
	{
		copy_vec3((vec3 *)&control->target_direction, &direction);
	}
	if (event->type_word != _legacy_event_angles_facing_and_aim)
	{
		copy_vec3((vec3 *)&control->head_direction, &direction);
	}
	*cursor += k_recorded_animation_legacy_angles_event_size;
}

// Copies one vector to the facing, aim and look directions. Event type 0xe leaves out facing, 0xd aim and 0xc
// look.
// @retail 0x29f370
void __stdcall recorded_animation_on_shared_vector(
	s_unit_control_input *control, s_recorded_animation_legacy_header const *event, byte **cursor)
{
	if (event->type_word != _legacy_event_vector_aim_and_look)
	{
		copy_vec3((vec3 *)&control->desired_heading,
			(vec3 *)((byte *)event + (long)sizeof(s_recorded_animation_legacy_header)));
	}
	if (event->type_word != _legacy_event_vector_facing_and_look)
	{
		copy_vec3((vec3 *)&control->target_direction,
			(vec3 *)((byte *)event + (long)sizeof(s_recorded_animation_legacy_header)));
	}
	if (event->type_word != _legacy_event_vector_facing_and_aim)
	{
		copy_vec3((vec3 *)&control->head_direction,
			(vec3 *)((byte *)event + (long)sizeof(s_recorded_animation_legacy_header)));
	}
	*cursor += k_recorded_animation_legacy_vector_event_size;
}

// The readers by address. Written this way to match the original's code, in which they are called only
// through a table (g_recorded_animation_legacy_handlers_table).
void *const g_recorded_animation_legacy_field_readers[] =
{
	(void *)recorded_animation_on_legacy_stance,
	(void *)recorded_animation_on_legacy_aiming,
	(void *)recorded_animation_on_legacy_flags,
	(void *)recorded_animation_on_legacy_primary,
	(void *)recorded_animation_on_legacy_movement,
	NULL,
	NULL,
	(void *)recorded_animation_on_facing_vector,
	(void *)recorded_animation_on_aim_vector,
	(void *)recorded_animation_on_look_vector,
	(void *)recorded_animation_on_shared_vector,
	(void *)recorded_animation_on_legacy_secondary,
	(void *)recorded_animation_on_shared_angles,
};
