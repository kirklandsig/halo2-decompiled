// @flags /O2 /Ob1 /Gr /arch:SSE
/* Reads the events of a version 4 recording that change a single field of the unit's controls, and adds
   signed byte turns to a yaw and a pitch. The version is that of the event format. The initial controls have a
   version of their own (recorded_animation_version_layouts.cpp).
   recorded_animation_event_decoder.cpp advances past the header and delay before calling the readers.
   Each reader consumes just its payload. directions and header are there for the decoder's own handlers, and
   the readers ignore them. The decoder's handler for byte turns calls recorded_animation_add_byte_angles
   and advances the cursor itself. */

#include "base_definitions.h"
#include "unit_control_input.h"
#include "recorded_animation_control_fields.h"

// The order of the two numbers in a turn and in a pair of angles
enum
{
	_recorded_angle_yaw = 0,
	_recorded_angle_pitch = 1
};

#define k_weapon_event_payload_size 2
#define k_movement_component_count 2

// Reads a signed byte into the unit stance identifier and advances the recording by one byte.
// @retail 0x29ec30
void __stdcall recorded_animation_on_stance(long directions, s_unit_control_input *control, long header, char **cursor)
{
	control->stance_name = **cursor;
	(*cursor)++;
}

// Reads a signed byte into the aiming mode and advances the recording by one byte.
// @retail 0x29ec50
void __stdcall recorded_animation_on_aiming_mode(long directions, s_unit_control_input *control, long header, char **cursor)
{
	control->aiming_mode = **cursor;
	(*cursor)++;
}

// Replaces the unit control flags with the next four bytes of the recording.
// @retail 0x29ec70
void __stdcall recorded_animation_on_control_flags(long directions, s_unit_control_input *control, long header, long **cursor)
{
	control->buttons = **cursor;
	(*cursor)++;
}

// Reads the requested primary weapon slot from the first byte of a two-byte payload.
// @retail 0x29ec90
void __stdcall recorded_animation_on_primary_weapon(long directions, s_unit_control_input *control, long header, byte **cursor)
{
	control->weapons.primary_index = **cursor;
	*cursor += k_weapon_event_payload_size;
}

// Reads the requested secondary weapon slot from the first byte of a two-byte payload.
// @retail 0x29ecb0
void __stdcall recorded_animation_on_secondary_weapon(long directions, s_unit_control_input *control, long header, byte **cursor)
{
	control->weapons.secondary_index = **cursor;
	*cursor += k_weapon_event_payload_size;
}

// Reads two movement components and sets vertical movement to zero.
// @retail 0x29ecd0
void __stdcall recorded_animation_on_movement(long directions, s_unit_control_input *control, long header, real **cursor)
{
	real *movement = *cursor;
	control->throttle.i = movement[0];
	control->throttle.j = movement[1];
	control->throttle.k = 0.0f;
	*cursor += k_movement_component_count;
}

// The readers by address. Written this way to match the original's code, in which they are called only
// through a table (g_recorded_animation_event_handlers_table, where the secondary weapon is event 23).
void *const g_recorded_animation_control_field_readers[] =
{
	(void *)recorded_animation_on_stance,
	(void *)recorded_animation_on_aiming_mode,
	(void *)recorded_animation_on_control_flags,
	(void *)recorded_animation_on_primary_weapon,
	(void *)recorded_animation_on_secondary_weapon,
	(void *)recorded_animation_on_movement,
};

// Adds signed yaw and pitch deltas in thousandths of a half turn. Outside [-1000, 1000],
// yaw moves back by just half a turn (not a full one; the original does the same). Pitch has no such adjustment.
// @retail 0x29ed00
void recorded_animation_add_byte_angles(const char *deltas, short *angles)
{
	angles[_recorded_angle_yaw] += deltas[_recorded_angle_yaw];
	if (angles[_recorded_angle_yaw] > k_recorded_animation_half_turn_units)
		angles[_recorded_angle_yaw] -= k_recorded_animation_half_turn_units;
	else if (angles[_recorded_angle_yaw] < -k_recorded_animation_half_turn_units)
		angles[_recorded_angle_yaw] += k_recorded_animation_half_turn_units;
	angles[_recorded_angle_pitch] += deltas[_recorded_angle_pitch];
}
