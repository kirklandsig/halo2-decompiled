// @flags /O2 /Gr
/* Reads the unit control that a recorded animation starts with. Each version of the control added fields, so
   there is one list of fields for each version. This version is separate from the one that selects the reader
   of the events in the recording. */

#include "layout_checks.h"
#include "unit_control_input.h"
#include <string.h>
#include "recorded_animation_version_layouts.h"

enum
{
	k_recorded_animation_minimum_control_version = 1,
	k_recorded_animation_control_version_count = 4,

	// Scalar tables bracket a single width. Vector tables repeat one code per component.
	k_swap_scalar_begin = -100,
	k_swap_scalar_end = -101,
	k_swap_vector_component = -4,
	k_byte_swap_signature = 'bysw'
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

/* size gives the byte count to copy, independently of definition->size. For example, the first
   field uses the byte swap definition but occupies a long. offset is the destination in the control.
   An offset of NONE skips the recorded bytes. A size of NONE ends the list. */
struct s_recorded_field
{
	s_byte_swap_definition *definition;
	long size;
	long offset;
};

extern char const g_byte_swap_byte_name[] = "byte";
long g_recorded_animation_swap_codes_byte_table[] =
{
	k_swap_scalar_begin, 1, (long)sizeof(byte), k_swap_scalar_end
};
s_byte_swap_definition g_recorded_animation_swap_def_byte =
{
	g_byte_swap_byte_name, sizeof(byte), g_recorded_animation_swap_codes_byte_table, k_byte_swap_signature, 0
};

extern char const g_byte_swap_word_name[] = "word";
long g_recorded_animation_swap_codes_word_table[] =
{
	k_swap_scalar_begin, 1, (long)sizeof(word), k_swap_scalar_end
};
s_byte_swap_definition g_recorded_animation_swap_def_word =
{
	g_byte_swap_word_name, sizeof(word), g_recorded_animation_swap_codes_word_table, k_byte_swap_signature, 0
};

extern char const g_byte_swap_long_type_name[] = "long";
long g_recorded_animation_swap_codes_long_table[] =
{
	k_swap_scalar_begin, 1, (long)sizeof(long), k_swap_scalar_end
};
s_byte_swap_definition g_recorded_animation_swap_def_long =
{
	g_byte_swap_long_type_name, sizeof(long), g_recorded_animation_swap_codes_long_table, k_byte_swap_signature, 0
};

extern char const g_byte_swap_real_vector2d_name[] = "real_vector2d";
long g_recorded_animation_swap_codes_vector2d_table[] =
{
	k_swap_vector_component, k_swap_vector_component
};
s_byte_swap_definition g_recorded_animation_swap_def_vector2d =
{
	g_byte_swap_real_vector2d_name, sizeof(point2f), g_recorded_animation_swap_codes_vector2d_table, k_byte_swap_signature, 0
};

extern char const g_byte_swap_real_vector3d_name[] = "real_vector3d";
long g_recorded_animation_swap_codes_vector3d_table[] =
{
	k_swap_vector_component, k_swap_vector_component, k_swap_vector_component
};
s_byte_swap_definition g_recorded_animation_swap_def_vector3d =
{
	g_byte_swap_real_vector3d_name, sizeof(vector3f), g_recorded_animation_swap_codes_vector3d_table, k_byte_swap_signature, 0
};

/* Version 1 stores the stance identifier, aiming mode, control flags, weapon set and both weapon slots.
   After two unused bytes come two movement components and the facing, aiming and looking vectors.
   Vertical movement stays zero. */
s_recorded_field g_recorded_animation_control_v1_fields_table[] =
{
	{ &g_recorded_animation_swap_def_byte, sizeof(long), offsetof(s_unit_control_input, stance_name) },
	{ &g_recorded_animation_swap_def_byte, sizeof(short), offsetof(s_unit_control_input, aiming_mode) },
	{ &g_recorded_animation_swap_def_word, sizeof(long), offsetof(s_unit_control_input, buttons) },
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
s_recorded_field g_recorded_animation_control_v2_fields_table[] =
{
	{ &g_recorded_animation_swap_def_long, sizeof(long), offsetof(s_unit_control_input, main_fire_pull) },
	{ NULL, NONE, NONE },
};

/* Version 3 adds the grenade index. */
s_recorded_field g_recorded_animation_version_3_fields[] =
{
	{ &g_recorded_animation_swap_def_word, sizeof(short), offsetof(s_unit_control_input, grenade_index) },
	{ NULL, NONE, NONE },
};

/* Version 4 adds the zoom level. */
s_recorded_field g_recorded_animation_version_4_fields[] =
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

// Clears the unit's controls, then reads the fields of versions 1 through control_version from the recording.
// Version zero counts as version 1. Before version 4 the zoom level stays at NONE.
// The cursor advances past skipped fields as well as those copied.
// @retail 0x2c4e10
void recorded_animation_read_unit_control(s_playback_unit_control_view *control, byte const **cursor, byte control_version)
{
	// Both event decoders pass a complete s_unit_control_input as an s_playback_unit_control_view.
	memset(control, 0, sizeof(s_unit_control_input));
	((s_unit_control_input *)control)->magnification_step = NONE;

	for (short version_index = 0;
		version_index < (control_version > k_recorded_animation_minimum_control_version ?
			control_version : k_recorded_animation_minimum_control_version);
		version_index++)
	{
		for (s_recorded_field const *field = g_recorded_animation_version_fields_table[version_index];
			field->size != NONE; field++)
		{
			if (field->offset != NONE)
			{
				memcpy((byte *)control + field->offset, *cursor, field->size);
			}
			*cursor += field->size;
		}
	}
}
