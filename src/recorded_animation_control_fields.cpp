// @flags /O2 /Ob1 /Gr /arch:SSE
/* The readers of the single fields in a recorded animation of the current format. Each copies one field into
   the control state that drives the unit and moves the cursor past it. recorded_animation_event_decoder.cpp
   calls them by event type. */

#include "base_definitions.h"
#include "unit_control_input.h"
#include "recorded_animation_control_fields.h"

// Reads a signed byte into the unit stance identifier and advances the recording by one byte.
// @retail 0x29ec30
void __stdcall recorded_animation_on_stance(long a, byte *dest, long c, char **cursor)
{
	((s_unit_control_input *)dest)->name = **cursor;
	(*cursor)++;
}

// Reads a signed byte into the aiming mode and advances the recording by one byte.
// @retail 0x29ec50
void __stdcall recorded_animation_on_aiming_mode(long a, byte *dest, long c, char **cursor)
{
	((s_unit_control_input *)dest)->aiming_mode = **cursor;
	(*cursor)++;
}

// Replaces the unit control flags with the next four bytes of the recording.
// @retail 0x29ec70
void __stdcall recorded_animation_on_control_flags(long a, byte *dest, long c, long **cursor)
{
	((s_unit_control_input *)dest)->input_bits = **cursor;
	(*cursor)++;
}

// Reads the requested primary weapon slot from the first byte of a two-byte payload.
// @retail 0x29ec90
void __stdcall recorded_animation_on_primary_weapon(long a, byte *dest, long c, byte **cursor)
{
	((s_unit_control_input *)dest)->weapons.primary_slot = **cursor;
	*cursor += 2;
}

// Reads the requested secondary weapon slot from the first byte of a two-byte payload.
// @retail 0x29ecb0
void __stdcall recorded_animation_on_secondary_weapon(long a, byte *dest, long c, byte **cursor)
{
	((s_unit_control_input *)dest)->weapons.secondary_slot = **cursor;
	*cursor += 2;
}

// Reads two movement components and sets vertical movement to zero.
// @retail 0x29ecd0
void __stdcall recorded_animation_on_movement(long a, byte *dest, long c, real **cursor)
{
	real *p = *cursor;
	((s_unit_control_input *)dest)->throttle.i = p[0];
	((s_unit_control_input *)dest)->throttle.j = p[1];
	((s_unit_control_input *)dest)->throttle.k = 0.0f;
	*cursor += 2;
}

// The readers by address. Written this way to match the original's code, in which they are called only
// through a table (g_recorded_animation_event_handlers_table).
void *const g_recorded_animation_control_field_readers[] =
{
	(void *)recorded_animation_on_stance,
	(void *)recorded_animation_on_aiming_mode,
	(void *)recorded_animation_on_control_flags,
	(void *)recorded_animation_on_primary_weapon,
	(void *)recorded_animation_on_secondary_weapon,
	(void *)recorded_animation_on_movement,
};

// Adds two signed bytes to a yaw and a pitch. The unit is a thousandth of half a turn. A yaw that passes 1000
// or -1000 is changed by 1000, which is half a turn and not a full one; the original does the same.
// @retail 0x29ed00
void recorded_animation_add_byte_angles(const char *data, short *controller)
{
	controller[0] += data[0];
	if (controller[0] > 1000)
		controller[0] -= 1000;
	else if (controller[0] < -1000)
		controller[0] += 1000;
	controller[1] += data[1];
}
