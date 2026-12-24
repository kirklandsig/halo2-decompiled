#include "base_definitions.h"

// @flags /O2 /Ob1 /Gr /arch:SSE

// Reads a signed byte into the unit stance identifier and advances the recording by one byte.
// @retail 0x29ec30
void __stdcall recorded_animation_on_stance(long a, byte *dest, long c, char **cursor)
{
	*(long *)(dest + 0x0) = **cursor;
	(*cursor)++;
}

// Reads a signed byte into the aiming mode and advances the recording by one byte.
// @retail 0x29ec50
void __stdcall recorded_animation_on_aiming_mode(long a, byte *dest, long c, char **cursor)
{
	*(short *)(dest + 0x4) = **cursor;
	(*cursor)++;
}

// Replaces the unit control flags with the next four bytes of the recording.
// @retail 0x29ec70
void __stdcall recorded_animation_on_control_flags(long a, byte *dest, long c, long **cursor)
{
	*(long *)(dest + 0x10) = **cursor;
	(*cursor)++;
}

// Reads the requested primary weapon slot from the first byte of a two-byte payload.
// @retail 0x29ec90
void __stdcall recorded_animation_on_primary_weapon(long a, byte *dest, long c, byte **cursor)
{
	dest[8] = **cursor;
	*cursor += 2;
}

// Reads the requested secondary weapon slot from the first byte of a two-byte payload.
// @retail 0x29ecb0
void __stdcall recorded_animation_on_secondary_weapon(long a, byte *dest, long c, byte **cursor)
{
	dest[9] = **cursor;
	*cursor += 2;
}

// Reads two movement components and sets vertical movement to zero.
// @retail 0x29ecd0
void __stdcall recorded_animation_on_movement(long a, byte *dest, long c, real **cursor)
{
	real *p = *cursor;
	*(real *)(dest + 0x14) = p[0];
	*(real *)(dest + 0x18) = p[1];
	*(real *)(dest + 0x1c) = 0.0f;
	*cursor += 2;
}

// Retail has these in a table of per-field readers (at 0x46cf78 in the XBE,
// continuing with functions not decompiled yet); the table keeps the
// parameters on the stack.
void *const g_recorded_animation_control_field_readers[] =
{
	(void *)recorded_animation_on_stance,
	(void *)recorded_animation_on_aiming_mode,
	(void *)recorded_animation_on_control_flags,
	(void *)recorded_animation_on_primary_weapon,
	(void *)recorded_animation_on_secondary_weapon,
	(void *)recorded_animation_on_movement,
};

// Adds signed byte changes to yaw and pitch and wraps yaw when it passes either limit.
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
