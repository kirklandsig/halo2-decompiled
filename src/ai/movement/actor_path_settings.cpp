// @flags /O2 /Gr
/* Works out what an actor may cross on its way: surfaces, jumps and obstacles. The character, squad,
   command script and vehicle determine it. */

#include "scenario_squads.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "command_scripts.h"
#include "actor_styles.h"
#include "squads.h"
#include "actor_path_settings.h"
#include "character_tag_accessors.h"
#include "ai_globals_definition.h"

enum
{
	k_default_path_link_mask = 0xff,
	k_edge_path_link_flag = 1, /* type 0, an edge between two sectors */
	k_path_link_mask_shift = 1, /* The masks in styles and orders start at link type 1. */
	k_driver_jump_mask = 1
};

// Returns the scenario's order with this index, or NULL for NONE.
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

// Set which kinds of links the actor may use, which jumps it can make and how it handles obstacles.
// Always return true, even when the character has no style or movement settings.
// @retail 0x1f9240
bool actor_build_path_settings(long actor_index, s_path_settings *settings)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_definition *character = (s_character_definition *)g_tag_instances[actor->character_index & k_tag_index_mask].bytes;
	s_ai_style *style = NULL;
	s_character_movement_view *movement;
	s_command_script *script;
	s_ai_style *script_style;

	// Links between sectors have types 0 edge, 1 jump, 2 vertical move, 5 climb and 6 jump onto a perch.
	// Type 7 identifies a breakable surface in the sector (e_pathfinding_link_type).
	// Style bit zero selects type 1. Type 0 is always enabled at done.
	// Bits 3, 4 and 5 of flags also let the actor vault, leap or climb over an obstacle (avoidance_search.cpp).
	// A missing style allows all eight low bits. A style with no masks allows only edges.
	if (character->style_tag_index != NONE)
	{
		style = (s_ai_style *)g_tag_instances[character->style_tag_index & k_tag_index_mask].bytes;
	}
	if (style)
	{
		if (style->path_link_mask_count > 0)
		{
			settings->flags = style->path_link_masks[0] << k_path_link_mask_shift;
		}
		else
		{
			settings->flags = 0;
		}
	}
	else
	{
		settings->flags = k_default_path_link_mask;
	}

	// Narrow the selection with the script override, or with the squad order or its style.
	if (actor->first_command_script_index != NONE &&
		(script = command_script_get(actor->first_command_script_index))->has_style_override &&
		(script_style = (s_ai_style *)g_tag_instances[script->style_tag_index & k_tag_index_mask].bytes)->path_link_mask_count > 0)
	{
		settings->flags &= script_style->path_link_masks[0] << k_path_link_mask_shift;
	}
	else if (actor->squad_index != NONE)
	{
		s_squad_datum *squad = &((s_squad_datum *)g_squads->data)[actor->squad_index & k_record_pool_index_mask];
		/* The volatile read matches the original's code. */
		s_scenario_order *order = path_scenario_order_get(*(short const volatile *)&squad->order_index);

		if (order)
		{
			long *masks;

			if (order->path_link_mask_count > 0)
			{
				masks = order->path_link_masks;
			}
			else
			{
				s_ai_style *order_style = scenario_order_get_style(order);

				if (!order_style || order_style->path_link_mask_count <= 0)
				{
					goto done;
				}
				masks = order_style->path_link_masks;
			}
			if (masks)
			{
				settings->flags &= masks[0] << k_path_link_mask_shift;
			}
		}
	}
done:
	settings->flags |= k_edge_path_link_flag;

	// Clear the obstacle limits before applying vehicle or character settings.
	// An obstacle's priority comes from its object definition, or from its physics body if that gives none.
	// These limits apply to eligible obstacles with positive priority. The actor can ignore them up to
	// max_ignore_priority or smash them up to max_smash_priority if the approach allows it.
	// Otherwise it can jump over nonbipeds from min_jump_priority through max_jump_priority.
	// See obstacle_list_collect_nearby.
	movement = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
	settings->skips_jump_mask_overlap_test = false;
	settings->jump_type_mask = 0;
	settings->marker_flags = 0;
	settings->max_ignore_priority = 0;
	settings->max_smash_priority = 0;
	settings->min_jump_priority = 0;
	settings->max_jump_priority = 0;

	// Drivers use only the vehicle's ignore priority and the lowest jump class.
	if (actor->is_driver)
	{
		s_character_vehicle_entry *vehicle_entry = actor_get_character_vehicle_entry(actor_index, object_get(actor->vehicle_index)->tag_index);

		if (vehicle_entry)
		{
			settings->max_ignore_priority = vehicle_entry->obstacle_ignore_priority;
		}
		settings->jump_type_mask = k_driver_jump_mask;
	}
	else if (movement)
	{
		/* Classes 1 through 6 allow jumps up to that class. Higher classes set all six bits
		   and skip the jump height test. The surface type must still be allowed.
		   Jumps between frames can still require a trajectory test. */
		if (movement->jump_height_class > 0)
		{
			settings->jump_type_mask = (1 << (movement->jump_height_class > k_jump_height_count ?
				k_jump_height_count : movement->jump_height_class)) - 1;
			if (movement->jump_height_class >= k_first_unrestricted_jump_class)
			{
				settings->skips_jump_mask_overlap_test = true;
			}
		}
		settings->marker_flags = movement->signed_marker_flags;
		settings->max_ignore_priority = movement->max_ignore_priority;
		settings->max_smash_priority = movement->max_smash_priority;
		settings->min_jump_priority = movement->min_jump_priority;
		settings->max_jump_priority = movement->max_jump_priority;
	}
	settings->transition_object_index = actor->transition_object_index;
	return true;
}
