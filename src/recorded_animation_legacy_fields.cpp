// @flags /O2 /Gr /arch:SSE
/* Legacy animation events start with a four-byte header giving the type and delay. Each reader
   updates the unit's controls and advances past the whole event. A turn can supply a vector or
   a pair of angles for several directions. recorded_animation_legacy_decoder.cpp selects the reader. */

#include "base_definitions.h"
#include "unit_control_input.h"
#include <math.h>
#include "recorded_animation_legacy_fields.h"

// Sets the unit stance identifier from the signed byte in a six-byte legacy event.
// @retail 0x29f180
void __stdcall recorded_animation_on_legacy_stance(byte *dest, byte *src, byte **cursor)
{
	((s_unit_control_input *)dest)->name = ((s_recorded_animation_short_event const *)src)->stance;
	*cursor += 6;
}

// Sets the aiming mode from the signed byte in a six-byte legacy event.
// @retail 0x29f1a0
void __stdcall recorded_animation_on_legacy_aiming(byte *dest, byte *src, byte **cursor)
{
	((s_unit_control_input *)dest)->aiming_mode = ((s_recorded_animation_short_event const *)src)->aiming_mode;
	*cursor += 6;
}

// Replaces the unit control flags with the 16 bits of the event; the upper 16 become 0.
// @retail 0x29f1c0
void __stdcall recorded_animation_on_legacy_flags(byte *dest, byte *src, byte **cursor)
{
	((s_unit_control_input *)dest)->input_bits = ((s_recorded_animation_short_event const *)src)->control_flags;
	*cursor += 6;
}

// Reads the requested primary weapon slot from a six-byte legacy event.
// @retail 0x29f1e0
void __stdcall recorded_animation_on_legacy_primary(byte *dest, byte *src, byte **cursor)
{
	((s_unit_control_input *)dest)->weapons.primary_slot = ((s_recorded_animation_short_event const *)src)->weapon_slot;
	*cursor += 6;
}

// Reads the requested secondary weapon slot from a six-byte legacy event.
// @retail 0x29f200
void __stdcall recorded_animation_on_legacy_secondary(byte *dest, byte *src, byte **cursor)
{
	((s_unit_control_input *)dest)->weapons.secondary_slot = ((s_recorded_animation_short_event const *)src)->weapon_slot;
	*cursor += 6;
}

struct vec3 { real x, y, z; };

static inline void copy_vec3(vec3 *d, const vec3 *s)
{
	*d = *s;
}

// Reads horizontal movement from a legacy event and clears the vertical component.
// @retail 0x29f220
void __stdcall recorded_animation_on_legacy_movement(byte *dest, real *src, byte **cursor)
{
	((s_unit_control_input *)dest)->throttle.i = src[1];
	((s_unit_control_input *)dest)->throttle.j = src[2];
	((s_unit_control_input *)dest)->throttle.k = 0.0f;
	*cursor += 12;
}

// Copies the three components of a legacy facing vector into the unit controls.
// @retail 0x29f250
void __stdcall recorded_animation_on_facing_vector(byte *dest, byte *src, byte **cursor)
{
	copy_vec3((vec3 *)(dest + 0x28), (vec3 *)(src + 4));
	*cursor += 16;
}

// Copies the three components of a legacy aiming vector into the unit controls.
// @retail 0x29f280
void __stdcall recorded_animation_on_aim_vector(byte *dest, byte *src, byte **cursor)
{
	copy_vec3((vec3 *)(dest + 0x34), (vec3 *)(src + 4));
	*cursor += 16;
}

// Copies the three components of a legacy look vector into the unit controls.
// @retail 0x29f2b0
void __stdcall recorded_animation_on_look_vector(byte *dest, byte *src, byte **cursor)
{
	copy_vec3((vec3 *)(dest + 0x40), (vec3 *)(src + 4));
	*cursor += 16;
}

// Turns a yaw and a pitch, in radians, into a vector and copies it to the facing, aim and look directions.
// Event type 0x15 leaves out facing, 0x14 aim and 0x13 look.
// @retail 0x29f2e0
void __stdcall recorded_animation_on_shared_angles(byte *dest, word *src, byte **cursor)
{
	real *f = (real *)src;
	real cp = (real)cos(f[2]);
	vec3 v;
	v.x = (real)cos(f[1]) * cp;
	v.y = (real)sin(f[1]) * cp;
	v.z = (real)sin(f[2]);
	if (src[0] != 0x15)
	{
		copy_vec3((vec3 *)(dest + 0x28), &v);
	}
	if (src[0] != 0x14)
	{
		copy_vec3((vec3 *)(dest + 0x34), &v);
	}
	if (src[0] != 0x13)
	{
		copy_vec3((vec3 *)(dest + 0x40), &v);
	}
	*cursor += 12;
}

// Copies one vector to the facing, aim and look directions. Event type 0xe leaves out facing, 0xd aim and 0xc
// look.
// @retail 0x29f370
void __stdcall recorded_animation_on_shared_vector(byte *dest, word *src, byte **cursor)
{
	if (src[0] != 0xe)
	{
		copy_vec3((vec3 *)(dest + 0x28), (vec3 *)(src + 2));
	}
	if (src[0] != 0xd)
	{
		copy_vec3((vec3 *)(dest + 0x34), (vec3 *)(src + 2));
	}
	if (src[0] != 0xc)
	{
		copy_vec3((vec3 *)(dest + 0x40), (vec3 *)(src + 2));
	}
	*cursor += 16;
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
	0,
	0,
	(void *)recorded_animation_on_facing_vector,
	(void *)recorded_animation_on_aim_vector,
	(void *)recorded_animation_on_look_vector,
	(void *)recorded_animation_on_shared_vector,
	(void *)recorded_animation_on_legacy_secondary,
	(void *)recorded_animation_on_shared_angles,
};
