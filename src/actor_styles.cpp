// @flags /O2 /Gr
/* Finds the actor's style and reads its default and weapon range choices.
   A style selects entries in the actor's character settings. It comes from a command
   script or the squad's orders. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "actor_styles.h"
#include "squads.h"
#include "scenario_squads.h"
#include "command_scripts.h"
#include "tag_links.h"

// Returns the style named by the order, or NULL.
// @retail 0x2729b0
s_ai_style *scenario_order_get_style(s_scenario_order *order)
{
	s_ai_style *result = 0;
	short style_index = order->style_index;

	if (style_index >= 0)
	{
		s_loaded_scenario *scenario = g_scenario;
		if (style_index < scenario->style_count)
		{
			// The scenario stores the array of style tag references as bytes.
			s_tag_reference *style_reference = &((s_tag_reference *)scenario->styles)[style_index];
			if (style_reference->tag_index != NONE)
				result = (s_ai_style *)g_tag_instances[style_reference->tag_index & k_tag_index_mask].bytes;
		}
	}

	return result;
}

// Returns the actor's style from its command script or squad order, or NULL if neither supplies one.
// A script override takes precedence if its style tag resolves. The volatile read matches the original's code.
// @retail 0x272a00
s_ai_style *actor_find_style(long actor_index)
{
	s_ai_style *result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->first_command_script_index != NONE)
	{
		s_command_script *script = command_script_get(actor->first_command_script_index);
		if (script->has_style_override)
		{
			result = (s_ai_style *)g_tag_instances[script->style_tag_index & k_tag_index_mask].bytes;
			if (result)
				return result;
		}
	}

	if (actor->squad_index != NONE)
	{
		s_squad_datum *squad = (s_squad_datum *)(g_squads->data + (actor->squad_index & k_record_pool_index_mask) * sizeof(s_squad_datum));
		short order_index = *(volatile short *)&squad->order_index;
		if (order_index != NONE)
		{
			// This computes &g_scenario->orders[order_index]. Using the same array through
			// order_data keeps the null test on the computed address.
			s_scenario_order *order = (s_scenario_order *)(g_scenario->order_data +
				order_index * (long)sizeof(s_scenario_order));
			if (order)
				return scenario_order_get_style(order);
		}
	}

	return result;
}

// Returns the style's zero-based default choice for character settings.
// Returns zero if the actor has no style.
// @retail 0x272ab0
short actor_get_style_default_index(long actor_index)
{
	short result = 0;
	s_ai_style *style = actor_find_style(actor_index);

	if (style)
		result = style->default_index;

	return result;
}

// Returns which range in the weapon settings the style selects: _weapon_range_first_override,
// _weapon_range_second_override or, with any other value, the default range. Positive choices in the
// style count from one. The style's default already counts from zero.
// @retail 0x272ad0
short ai_style_weapon_range_index(s_ai_style const *style)
{
	if (style->block_indices[_style_weapon_range_block] <= 0)
		return style->default_index;

	return style->block_indices[_style_weapon_range_block] - 1;
}
