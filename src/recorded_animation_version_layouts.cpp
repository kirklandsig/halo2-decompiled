// @flags /O2 /Gr
/* Reads the unit control that a recorded animation starts with. Each version of the control added fields, so
   there is one list of fields for each version. This version is separate from the one that selects the reader
   of the events in the recording. */

#include "base_definitions.h"
#include "unit_control_input.h"
#include <string.h>
#include "recorded_animation_version_layouts.h"

enum
{
	k_recorded_animation_minimum_control_version = 1,
	k_recorded_animation_control_version_count = 4
};

/* The swap codes describe how to change the byte order of a value of this type. The reader in this
   file copies the bytes as they are and ignores the codes. */
struct s_byte_swap_definition
{
	char const *name;
	long size;
	long const *codes;
	long signature;
	long unknown10;
};

/* The size counts bytes in the recording and the offset gives the destination in the control.
   An offset of NONE skips the recorded bytes. A size of NONE ends the list. */
struct s_recorded_field
{
	s_byte_swap_definition *definition;
	long size;
	long offset;
};

extern char const g_byte_swap_byte_name[] = "byte";
long g_recorded_animation_swap_codes_byte_table[4] = { -100, 1, 1, -101 };
s_byte_swap_definition g_recorded_animation_swap_def_byte = { g_byte_swap_byte_name, sizeof(byte), g_recorded_animation_swap_codes_byte_table, 'bysw', 0 };
extern char const g_byte_swap_word_name[] = "word";
long g_recorded_animation_swap_codes_word_table[4] = { -100, 1, 2, -101 };
s_byte_swap_definition g_recorded_animation_swap_def_word = { g_byte_swap_word_name, sizeof(word), g_recorded_animation_swap_codes_word_table, 'bysw', 0 };
extern char const g_byte_swap_long_type_name[] = "long";
long g_recorded_animation_swap_codes_long_table[4] = { -100, 1, 4, -101 };
s_byte_swap_definition g_recorded_animation_swap_def_long = { g_byte_swap_long_type_name, sizeof(long), g_recorded_animation_swap_codes_long_table, 'bysw', 0 };
extern char const g_byte_swap_real_vector2d_name[] = "real_vector2d";
long g_recorded_animation_swap_codes_vector2d_table[2] = { -4, -4 };
s_byte_swap_definition g_recorded_animation_swap_def_vector2d = { g_byte_swap_real_vector2d_name, sizeof(point2f), g_recorded_animation_swap_codes_vector2d_table, 'bysw', 0 };
extern char const g_byte_swap_real_vector3d_name[] = "real_vector3d";
long g_recorded_animation_swap_codes_vector3d_table[3] = { -4, -4, -4 };
s_byte_swap_definition g_recorded_animation_swap_def_vector3d = { g_byte_swap_real_vector3d_name, sizeof(vector3f), g_recorded_animation_swap_codes_vector3d_table, 'bysw', 0 };

/* Version 1 stores the stance, aiming mode, control flags, weapon set and both weapon slots.
   After two unused bytes come two movement components and the facing, aiming and looking vectors.
   Vertical movement stays zero. */
s_recorded_field g_recorded_animation_control_v1_fields_table[12] =
{
	{ &g_recorded_animation_swap_def_byte, sizeof(long), offsetof(s_unit_control_input, name) },
	{ &g_recorded_animation_swap_def_byte, sizeof(short), offsetof(s_unit_control_input, aiming_mode) },
	{ &g_recorded_animation_swap_def_word, sizeof(long), offsetof(s_unit_control_input, input_bits) },
	{ &g_recorded_animation_swap_def_word, sizeof(short), offsetof(s_unit_control_input, weapon_set_identifier) },
	{ &g_recorded_animation_swap_def_byte, sizeof(char), offsetof(s_unit_control_input, main_hand_slot) },
	{ &g_recorded_animation_swap_def_byte, sizeof(char), offsetof(s_unit_control_input, offhand_slot) },
	{ &g_recorded_animation_swap_def_word, sizeof(word), NONE },
	{ &g_recorded_animation_swap_def_vector2d, sizeof(point2f), offsetof(s_unit_control_input, throttle) },
	{ &g_recorded_animation_swap_def_vector3d, sizeof(vector3f), offsetof(s_unit_control_input, desired_heading) },
	{ &g_recorded_animation_swap_def_vector3d, sizeof(vector3f), offsetof(s_unit_control_input, target_direction) },
	{ &g_recorded_animation_swap_def_vector3d, sizeof(vector3f), offsetof(s_unit_control_input, head_direction) },
	{ NULL, NONE, NONE },
};

/* Version 2 adds the pull of the main trigger. */
s_recorded_field g_recorded_animation_control_v2_fields_table[2] =
{
	{ &g_recorded_animation_swap_def_long, sizeof(long), offsetof(s_unit_control_input, main_fire_pull) },
	{ NULL, NONE, NONE },
};

/* Version 3 adds the grenade index. */
s_recorded_field g_recorded_animation_version_3_fields[2] =
{
	{ &g_recorded_animation_swap_def_word, sizeof(short), offsetof(s_unit_control_input, grenade_index) },
	{ NULL, NONE, NONE },
};

/* Version 4 adds the zoom level. */
s_recorded_field g_recorded_animation_version_4_fields[2] =
{
	{ &g_recorded_animation_swap_def_word, sizeof(short), offsetof(s_unit_control_input, magnification_step) },
	{ NULL, NONE, NONE },
};

/* Each list adds fields to the previous version, starting with version 1 at index 0. */
s_recorded_field *g_recorded_animation_version_fields_table[k_recorded_animation_control_version_count] =
{
	g_recorded_animation_control_v1_fields_table,
	g_recorded_animation_control_v2_fields_table,
	g_recorded_animation_version_3_fields,
	g_recorded_animation_version_4_fields
};

/* Only the zoom level needs a nonzero default in the 0x7c-byte control. */
struct playback_unit_control_view
{
	byte unknown00[0xc];
	short requested_zoom_level;
	byte unknown0e[0x7c - 0xe];
};

// Clears the control, fills it with the fields of all versions up to the recording's own and moves the cursor
// past them. Version 0 is read as version 1. Recordings before version 4 have no zoom level and keep NONE.
// @retail 0x2c4e10
void recorded_animation_read_unit_control(playback_unit_control_view *control, byte const **cursor, byte version)
{
	memset(control, 0, sizeof(*control));
	control->requested_zoom_level = NONE;
	for (short version_index = 0; version_index < (version > k_recorded_animation_minimum_control_version ? version : k_recorded_animation_minimum_control_version); version_index++)
	{
		for (s_recorded_field const *field = g_recorded_animation_version_fields_table[version_index]; field->size != NONE; field++)
		{
			if (field->offset != NONE)
			{
				memcpy((byte *)control + field->offset, *cursor, field->size);
			}
			*cursor += field->size;
		}
	}
}
