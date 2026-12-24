/* RECORDED_ANIMATION_VERSION_LAYOUTS.CPP: reading a recorded unit control from a recording, by
   the field lists of each recording version */

#include "base_definitions.h"
#include <string.h>

// @flags /O2 /Gr

/* how a type's bytes are swapped: its name, size and swap codes */
struct s_byte_swap_definition
{
	char const *name;
	long size;
	long const *codes;
	long signature;
	long unknown10;
};

/* a field of the recorded control: its size in the recording and its offset
   in the control (NONE when the field is skipped) */
struct s_recorded_field
{
	s_byte_swap_definition *definition;
	long size;
	long offset;
};

extern char const g_byte_swap_byte_name[] = "byte";
long g_recorded_animation_swap_codes_byte_table[4] = { -100, 1, 1, -101 };
s_byte_swap_definition g_recorded_animation_swap_def_byte = { g_byte_swap_byte_name, 1, g_recorded_animation_swap_codes_byte_table, 'bysw', 0 };
extern char const g_byte_swap_word_name[] = "word";
long g_recorded_animation_swap_codes_word_table[4] = { -100, 1, 2, -101 };
s_byte_swap_definition g_recorded_animation_swap_def_word = { g_byte_swap_word_name, 2, g_recorded_animation_swap_codes_word_table, 'bysw', 0 };
extern char const g_byte_swap_long_type_name[] = "long";
long g_recorded_animation_swap_codes_long_table[4] = { -100, 1, 4, -101 };
s_byte_swap_definition g_recorded_animation_swap_def_long = { g_byte_swap_long_type_name, 4, g_recorded_animation_swap_codes_long_table, 'bysw', 0 };
extern char const g_byte_swap_real_vector2d_name[] = "real_vector2d";
long g_recorded_animation_swap_codes_vector2d_table[2] = { -4, -4 };
s_byte_swap_definition g_recorded_animation_swap_def_vector2d = { g_byte_swap_real_vector2d_name, 8, g_recorded_animation_swap_codes_vector2d_table, 'bysw', 0 };
extern char const g_byte_swap_real_vector3d_name[] = "real_vector3d";
long g_recorded_animation_swap_codes_vector3d_table[3] = { -4, -4, -4 };
s_byte_swap_definition g_recorded_animation_swap_def_vector3d = { g_byte_swap_real_vector3d_name, 12, g_recorded_animation_swap_codes_vector3d_table, 'bysw', 0 };

/* the fields each recording version adds */
s_recorded_field g_recorded_animation_control_v1_fields_table[12] =
{
	{ &g_recorded_animation_swap_def_byte, 4, 0 },
	{ &g_recorded_animation_swap_def_byte, 2, 4 },
	{ &g_recorded_animation_swap_def_word, 4, 0x10 },
	{ &g_recorded_animation_swap_def_word, 2, 6 },
	{ &g_recorded_animation_swap_def_byte, 1, 8 },
	{ &g_recorded_animation_swap_def_byte, 1, 9 },
	{ &g_recorded_animation_swap_def_word, 2, NONE },
	{ &g_recorded_animation_swap_def_vector2d, 8, 0x14 },
	{ &g_recorded_animation_swap_def_vector3d, 12, 0x28 },
	{ &g_recorded_animation_swap_def_vector3d, 12, 0x34 },
	{ &g_recorded_animation_swap_def_vector3d, 12, 0x40 },
	{ 0, NONE, NONE },
};

s_recorded_field g_recorded_animation_control_v2_fields_table[2] =
{
	{ &g_recorded_animation_swap_def_long, 4, 0x20 },
	{ 0, NONE, NONE },
};

s_recorded_field g_recorded_animation_version_3_fields[2] =
{
	{ &g_recorded_animation_swap_def_word, 2, 0xa },
	{ 0, NONE, NONE },
};

s_recorded_field g_recorded_animation_version_4_fields[2] =
{
	{ &g_recorded_animation_swap_def_word, 2, 0xc },
	{ 0, NONE, NONE },
};

s_recorded_field *g_recorded_animation_version_fields_table[4] = { g_recorded_animation_control_v1_fields_table, g_recorded_animation_control_v2_fields_table, g_recorded_animation_version_3_fields, g_recorded_animation_version_4_fields };

/* the recorded control (0x7c bytes), as the reader fills it */
struct playback_unit_control_view
{
	byte unknown00[0xc];
	short requested_zoom_level;
	byte unknown0e[0x7c - 0xe];
};

// Initializes unit controls, copies the fields stored by the recording version and advances the cursor.
// @retail 0x2c4e10
void recorded_animation_read_unit_control(playback_unit_control_view *control, byte const **cursor, byte version)
{
	memset(control, 0, sizeof(*control));
	control->requested_zoom_level = NONE;
	for (short v = 0; v < (version > 1 ? version : 1); v++)
	{
		for (s_recorded_field const *field = g_recorded_animation_version_fields_table[v]; field->size != NONE; field++)
		{
			if (field->offset != NONE)
			{
				memcpy((byte *)control + field->offset, *cursor, field->size);
			}
			*cursor += field->size;
		}
	}
}
