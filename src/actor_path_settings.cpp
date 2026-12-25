// @flags /O2 /Gr
/* The character, squad, command script and vehicle determine which routes an actor may take. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "command_scripts.h"
#include "actor_styles.h"
#include "actor_path_settings.h"
#include "character_tag_accessors.h"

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

/* A squad's order can supply path masks directly or through its style. */

struct s_scenario_order_path_masks
{
	byte unknown00[0x6c];
	long mask_count;
	long *masks;
	byte unknown74[0x7c - 0x74];
};

struct s_path_scenario_view
{
	byte unknown000[0x240];
	long order_count;
	s_scenario_order_path_masks *orders;
};

inline s_scenario_order_path_masks *scenario_order_get_path_masks(short order_index)
{
	s_scenario_order_path_masks *result = NULL;

	if (order_index != NONE)
	{
		result = &((s_path_scenario_view *)g_scenario)->orders[order_index];
	}
	else
	{
		result = NULL;
	}
	return result;
}

// The character style selects path surfaces (0xff without a style). A command script override
// narrows the selection, otherwise the squad's order or its style can do so. Surface 0 is always allowed.
// Drivers use jump mask 1 and only take the ignore priority from the vehicle entry.
// @retail 0x1f9240
bool actor_build_path_settings(long actor_index, s_path_settings *settings)
{
	s_actor_view *actor = actor_get(actor_index);
	s_path_character_tag *character = (s_path_character_tag *)g_tag_instances[actor->character_index & 0xffff].bytes;
	s_path_mask_tag *style = NULL;
	s_path_movement_properties *properties;
	s_command_script *script;
	s_path_mask_tag *script_style;

	if (character->style_tag_index != NONE)
	{
		style = (s_path_mask_tag *)g_tag_instances[character->style_tag_index & 0xffff].bytes;
	}
	if (style)
	{
		if (style->mask_count > 0)
		{
			settings->flags = style->masks[0] << 1;
		}
		else
		{
			settings->flags = 0;
		}
	}
	else
	{
		settings->flags = 0xff;
	}

	if (actor->first_command_script_index != NONE && (script = command_script_get(actor->first_command_script_index))->has_style_override &&
		(script_style = (s_path_mask_tag *)g_tag_instances[script->style_tag_index & 0xffff].bytes)->mask_count > 0)
	{
		settings->flags &= script_style->masks[0] << 1;
	}
	else if (actor->squad_index != NONE)
	{
		s_squad_style_view *squad = &((s_squad_style_view *)g_squads->data)[actor->squad_index & 0xffff];
		/* The volatile read matches the original's code. */
		s_scenario_order_path_masks *order = scenario_order_get_path_masks(*(short const volatile *)&squad->order_index);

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
				settings->flags &= masks[0] << 1;
			}
		}
	}
done:
	settings->flags |= 1;

	properties = (s_path_movement_properties *)character_movement_settings_get(actor->character_index);
	settings->ignores_jump_mask = false;
	settings->jump_type_mask = 0;
	settings->marker_flags = 0;
	settings->max_ignore_priority = 0;
	settings->max_smash_priority = 0;
	settings->min_jump_priority = 0;
	settings->max_jump_priority = 0;
	if (actor->is_driver)
	{
		s_tag_element *element = actor_get_character_vehicle_entry(actor_index, object_get(actor->vehicle_index)->tag_index);

		if (element)
		{
			settings->max_ignore_priority = element->obstacle_ignore_priority;
		}
		settings->jump_type_mask = 1;
	}
	else if (properties)
	{
		/* Classes 1 through 6 allow jumps up to that class. Higher classes bypass the mask test. */
		if (properties->jump_height_class > 0)
		{
			settings->jump_type_mask = (1 << (properties->jump_height_class > 6 ? 6 : properties->jump_height_class)) - 1;
			if (properties->jump_height_class >= 7)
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
