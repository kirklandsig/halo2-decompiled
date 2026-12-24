// @flags /O2 /Gr
/* Works out what an actor may path through, from its character, squad, command script and vehicle. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "command_scripts.h"
#include "actor_character_variants.h"
#include "actor_path_settings.h"

long character_movement_settings_get(long index);

/* a style tag; the first of its masks says what kinds of path surface may be used */
struct s_path_mask_tag
{
	byte unknown00[0x4c];
	long mask_count;
	long *masks;
};

/* the character tag, with the style it refers to */
struct s_path_character_tag
{
	byte unknown00[0x20];
	long style_tag_index;
};

/* the movement settings of a character (character_movement_settings_get) */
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

/* a squad (g_squads) and its definition in the scenario, which has masks like those of a style */
struct s_path_squad_view
{
	byte unknown00[0x2a];
	short definition_index;
	byte unknown2c[0x98 - 0x2c];
};

struct s_path_squad_definition
{
	byte unknown00[0x6c];
	long mask_count;
	long *masks;
	byte unknown74[0x7c - 0x74];
};

struct s_path_scenario_view
{
	byte unknown000[0x240];
	long squad_definition_count;
	s_path_squad_definition *squad_definitions;
};

inline s_path_squad_definition *path_squad_definition_get(short index)
{
	s_path_squad_definition *result = NULL;

	if (index != NONE)
	{
		result = &((s_path_scenario_view *)g_scenario)->squad_definitions[index];
	}
	else
	{
		result = NULL;
	}
	return result;
}

// Fills in the path settings. flags has a bit for each type of path surface: the style of the character
// allows some of them (all without a style), the style of the actor's command script or else its squad
// limits them further, and bit 0 is always set. The jump and obstacle limits come from the character, or
// for a driver from its settings for the vehicle. Jump height class 7 lifts the limit on jumps.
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
		(script_style = (s_path_mask_tag *)g_tag_instances[script->style_index & 0xffff].bytes)->mask_count > 0)
	{
		settings->flags &= script_style->masks[0] << 1;
	}
	else if (actor->squad_index != NONE)
	{
		s_path_squad_view *squad = &((s_path_squad_view *)g_squads->data)[actor->squad_index & 0xffff];
		/* the volatile read matches the original's code */
		s_path_squad_definition *definition = path_squad_definition_get(*(short const volatile *)&squad->definition_index);

		if (definition)
		{
			long *masks;

			if (definition->mask_count > 0)
			{
				masks = definition->masks;
			}
			else
			{
				s_path_mask_tag *variant = (s_path_mask_tag *)scenario_starting_location_get_variant((s_scenario_starting_location_variant *)definition);

				if (!variant || variant->mask_count <= 0)
				{
					goto done;
				}
				masks = variant->masks;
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
