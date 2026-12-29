// @flags /O2 /Ob1 /arch:SSE /Gr
/* Scripts read globals through hs_global_get_value. After a script writes a slot,
   hs_global_commit_value copies the value to the engine if the slot is bound.
   It also marks objects so the game can clear references to them on deletion.
   Script globals share a pool of eight-byte slots. The first 1,053 are reserved for external globals,
   which can mirror live engine variables.
   The scenario's globals occupy the slots that follow. */

#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "script_object_list.h"
#include "hs_global_values.h"
#include "hs_scheduler.h"
#include "hs_script_execution.h"

// Returns a script global's full slot value. For an external global, it first refreshes only the bytes
// its type uses. Scenario globals already hold their current value in the pool.
// @retail 0x209bc0
long hs_global_get_value(short global_index)
{
	hs_global_refresh_external(global_index);

	long index = global_index;

	return ((s_hs_global_value *)g_hs_global_values->data)[HS_GLOBAL_SLOT(index)].value.bits;
}

// Copies an external global's value from the engine into its slot. Scenario globals stay unchanged.
// An unbound global reads as zero, an empty string or NONE, depending on its type.
// @retail 0x20a2e0
void hs_global_refresh_external(short global_index)
{
	if (global_index & k_hs_external_global_flag)
	{
		long index = global_index;
		long slot = index & k_hs_global_index_mask;

		// The repeated test matches the original's code. The outer test already excludes scenario globals, which need
		// the offset.
		if (!(index & k_hs_external_global_flag))
		{
			slot += k_hs_engine_global_count;
		}

		s_hs_global_value *slot_value = &((s_hs_global_value *)g_hs_global_values->data)[slot];
		s_hs_external_global *global = g_hs_builtin_global_lookup_table[global_index & k_hs_global_index_mask];

		// Read the bytes used by the declared type, with a default for unbound globals.
		switch (global->type)
		{
		case _hs_type_boolean:
			slot_value->value.byte_value = global->address ? *(byte *)global->address : (byte)0;
			goto done;
		case _hs_type_real:
			slot_value->value.real_value = global->address ? *(real *)global->address : 0.f;
			goto done;
		case _hs_type_short_integer:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)0;
			goto done;
		case _hs_type_long_integer:
			slot_value->value.bits = global->address ? *(dword *)global->address : 0;
			goto done;
		case _hs_type_string:
			slot_value->value.bits = global->address ? *(dword *)global->address : (dword)g_hs_empty_string_default;
			goto done;
		case _hs_type_script:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_string_id:
			slot_value->value.bits = global->address ? *(dword *)global->address : 0;
			goto done;
		case _hs_type_unit_seat_mapping:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_trigger_volume:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_cutscene_flag:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_cutscene_camera_point:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_cutscene_title:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_cutscene_recording:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_device_group:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_ai:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_ai_command_list:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_ai_command_script:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_ai_behavior:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_ai_orders:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_starting_profile:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_conversation:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_structure_bsp:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_navpoint:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_point_reference:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_style:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_hud_message:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_object_list:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;

		// Tag indices
		case _hs_type_sound:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_effect:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_damage:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_looping_sound:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_animation_graph:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_damage_effect:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_object_definition:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_bitmap:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_shader:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_render_model:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_structure_definition:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_lightmap_definition:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;

		// Script enums
		case _hs_type_game_difficulty:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_team:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_actor_type:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_hud_corner:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_model_state:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		case _hs_type_network_event:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;

		// Object indices and scenario names
		case _hs_type_object:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_unit:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_vehicle:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_weapon:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_device:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_scenery:
			slot_value->value.bits = global->address ? *(dword *)global->address : NONE;
			goto done;
		case _hs_type_object_name:
			slot_value->value.short_integer = global->address ? *(short *)global->address : (short)NONE;
			goto done;
		}
done:
		;
	}
}

// HS_OBJECT_FLAGS(index) gives the address of OBJECT_DATUM_AT(index)->object_flags.
// The list walk uses byte offsets for both the object pointer and the object flags to match the original's code.
#define HS_OBJECT_FLAGS(index) \
	((dword *)(*(byte **)(g_object_headers->data + ((index) & k_record_pool_index_mask) * \
		(long)sizeof(s_object_header_datum) + \
		(long)offsetof(s_object_header_datum, object)) + (long)offsetof(s_object_common_datum, object_flags)))

/* Copies the slot's value to the engine if it has external storage and marks objects referenced
   by either kind of global. For types from _hs_type_object through _hs_type_scenery and for
   object lists, it sets k_hs_object_referenced_flag on each referenced object. This tells
   hs_on_object_deleted to check the globals for references to the object. */
// @retail 0x20a490
void hs_global_commit_value(short global_index)
{
	word external = global_index & k_hs_external_global_flag;
	short type = external
		? g_hs_builtin_global_lookup_table[global_index & k_hs_global_index_mask]->type
		: g_scenario->globals[global_index & k_hs_global_index_mask].type;
	long index = global_index;
	long slot = HS_GLOBAL_SLOT(index);
	s_hs_global_value *slot_value = &((s_hs_global_value *)g_hs_global_values->data)[slot];
	if (external)
	{
		s_hs_external_global *global = g_hs_builtin_global_lookup_table[global_index & k_hs_global_index_mask];
		// Each store uses the engine variable's width so a short index or enum cannot overwrite adjacent bytes.
		switch (type)
		{
		case _hs_type_boolean:
			if (global->address)
				*(byte *)global->address = slot_value->value.byte_value;
			break;
		case _hs_type_real:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_short_integer:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_long_integer:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_string:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_script:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_string_id:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_unit_seat_mapping:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_trigger_volume:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_cutscene_flag:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_cutscene_camera_point:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_cutscene_title:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_cutscene_recording:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_device_group:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_ai:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_ai_command_list:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_ai_command_script:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_ai_behavior:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_ai_orders:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_starting_profile:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_conversation:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_structure_bsp:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_navpoint:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_point_reference:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_style:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_hud_message:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_object_list:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;

		// Tag indices
		case _hs_type_sound:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_effect:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_damage:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_looping_sound:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_animation_graph:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_damage_effect:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_object_definition:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_bitmap:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_shader:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_render_model:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_structure_definition:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_lightmap_definition:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;

		// Script enums
		case _hs_type_game_difficulty:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_team:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_actor_type:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_hud_corner:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_model_state:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		case _hs_type_network_event:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;

		// Object indices and scenario names
		case _hs_type_object:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_unit:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_vehicle:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_weapon:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_device:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_scenery:
			if (global->address)
				*(dword *)global->address = slot_value->value.bits;
			break;
		case _hs_type_object_name:
			if (global->address)
				*(word *)global->address = slot_value->value.word_value;
			break;
		}
	}

	// Mark objects referenced by either scenario or external globals.
	if (type >= _hs_type_object && type <= _hs_type_scenery)
	{
		long object_index = slot_value->value.bits;
		if (object_index != NONE)
		{
			dword *flags = HS_OBJECT_FLAGS(object_index);
			*flags |= k_hs_object_referenced_flag;
		}
	}
	else if (type == _hs_type_object_list)
	{
		long reference_index;
		for (long object_index = object_list_begin_walk_inlined(slot_value->value.bits, &reference_index);
			object_index != NONE;
			object_index = object_list_advance_reference_inlined(&reference_index))
		{
			dword *flags = HS_OBJECT_FLAGS(object_index);
			*flags |= k_hs_object_referenced_flag;
		}
	}
}
