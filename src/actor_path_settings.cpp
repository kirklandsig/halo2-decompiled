// @flags /O2 /Gr
/* The character, squad, command script and vehicle determine which routes an actor may take. */

#include "scenario_squads.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "command_scripts.h"
#include "actor_styles.h"
#include "actor_path_settings.h"
#include "character_tag_accessors.h"
#include "ai_globals_definition.h"

enum
{
	k_default_path_surface_mask = 0xff,
	k_base_path_surface_flag = 1,
	k_path_surface_mask_shift = 1,
	k_driver_jump_mask = 1,
	k_first_unrestricted_jump_class = 7
};

/* The first style mask selects the allowed path surface types. */
struct s_path_mask_tag
{
	byte unknown00[0x4c];
	long mask_count;
	long *masks;
};

struct s_path_character_tag
{
	byte unknown00[0x20];
	long style_tag_index;
};

/* These limits come from character_movement_settings_get. */
struct s_path_movement_properties
{
	byte unknown00[0x10];
	short min_jump_priority;
	short max_jump_priority;
	short max_ignore_priority;
	short max_smash_priority;
	byte unknown18[2];
	short jump_height_class;
	long marker_flags;
};

inline s_scenario_order *path_scenario_order_get(short order_index)
{
	s_scenario_order *result = NULL;

	if (order_index != NONE)
	{
		result = &g_scenario->orders[order_index];
	}
	else
	{
		result = NULL;
	}
	return result;
}

// @retail 0x1f9240
bool actor_build_path_settings(long actor_index, s_path_settings *settings)
{
	s_actor_view *actor = actor_get(actor_index);
	s_path_character_tag *character = (s_path_character_tag *)g_tag_instances[actor->character_index & 0xffff].bytes;
	s_path_mask_tag *style = NULL;
	s_path_movement_properties *properties;
	s_command_script *script;
	s_path_mask_tag *script_style;

	// Style bit zero selects surface type 1. Type 0 (an edge) is always enabled at done.
	// A missing style allows all eight low bits. A style with no masks allows only edges.
	if (character->style_tag_index != NONE)
	{
		style = (s_path_mask_tag *)g_tag_instances[character->style_tag_index & 0xffff].bytes;
	}
	if (style)
	{
		if (style->mask_count > 0)
		{
			settings->flags = style->masks[0] << k_path_surface_mask_shift;
		}
		else
		{
			settings->flags = 0;
		}
	}
	else
	{
		settings->flags = k_default_path_surface_mask;
	}

	// Narrow the selection with the script override, or with the squad order or its style.
	if (actor->first_command_script_index != NONE &&
		(script = command_script_get(actor->first_command_script_index))->has_style_override &&
		(script_style = (s_path_mask_tag *)g_tag_instances[script->style_tag_index & 0xffff].bytes)->mask_count > 0)
	{
		settings->flags &= script_style->masks[0] << k_path_surface_mask_shift;
	}
	else if (actor->squad_index != NONE)
	{
		s_squad_style_view *squad = &((s_squad_style_view *)g_squads->data)[actor->squad_index & 0xffff];
		/* The volatile read matches the original's code. */
		s_scenario_order *order = path_scenario_order_get(*(short const volatile *)&squad->order_index);

		if (order)
		{
			long *masks;

			if (order->mask_count > 0)
			{
				masks = order->masks;
			}
			else
			{
				s_path_mask_tag *order_style = (s_path_mask_tag *)scenario_order_get_style((s_scenario_order_style *)order);

				if (!order_style || order_style->mask_count <= 0)
				{
					goto done;
				}
				masks = order_style->masks;
			}
			if (masks)
			{
				settings->flags &= masks[0] << k_path_surface_mask_shift;
			}
		}
	}
done:
	settings->flags |= k_base_path_surface_flag;

	// Clear the obstacle limits before applying vehicle or character settings.
	properties = (s_path_movement_properties *)character_movement_settings_get(actor->character_index);
	settings->ignores_jump_mask = false;
	settings->jump_type_mask = 0;
	settings->marker_flags = 0;
	settings->max_ignore_priority = 0;
	settings->max_smash_priority = 0;
	settings->min_jump_priority = 0;
	settings->max_jump_priority = 0;

	// Drivers use only the vehicle's ignore priority and the lowest jump class.
	if (actor->is_driver)
	{
		s_tag_element *vehicle = actor_get_character_vehicle_entry(actor_index, object_get(actor->vehicle_index)->tag_index);

		if (vehicle)
		{
			settings->max_ignore_priority = vehicle->obstacle_ignore_priority;
		}
		settings->jump_type_mask = k_driver_jump_mask;
	}
	else if (properties)
	{
		/* Classes 1 through 6 allow jumps up to that class. Higher classes set all six bits
		   and skip the surface mask test. Jumps between frames can still require a trajectory test. */
		if (properties->jump_height_class > 0)
		{
			settings->jump_type_mask = (1 << (properties->jump_height_class > k_jump_height_count ?
				k_jump_height_count : properties->jump_height_class)) - 1;
			if (properties->jump_height_class >= k_first_unrestricted_jump_class)
			{
				settings->ignores_jump_mask = true;
			}
		}
		settings->marker_flags = properties->marker_flags;
		settings->max_ignore_priority = properties->max_ignore_priority;
		settings->max_smash_priority = properties->max_smash_priority;
		settings->min_jump_priority = properties->min_jump_priority;
		settings->max_jump_priority = properties->max_jump_priority;
	}
	settings->transition_object_index = actor->transition_object_index;
	return true;
}
