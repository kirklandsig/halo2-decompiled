// @flags /O2 /Gr
/* An actor takes its style from its command script or its squad's orders. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "actor_styles.h"

/* Each order can name an entry in the scenario's style table. */
struct s_scenario_style_entry
{
	long unknown0;
	long tag_index;
};

struct s_scenario_styles_view
{
	byte unknown000[0x150];
	long style_count;
	s_scenario_style_entry *styles;
	byte unknown158[0x244 - 0x158];
	byte *order_data;
};

/* A command script can override the squad's style. */
struct s_command_script_style_view
{
	byte unknown00[0x86];
	bool has_style_override;
	byte unknown87;
	long style_tag_index;
	byte unknown8c[0xd4 - 0x8c];
};

// Returns the style named by the order, or NULL.
// @retail 0x2729b0
void *scenario_order_get_style(s_scenario_order_style *order)
{
	void *result = 0;
	short style_index = order->style_index;

	if (style_index >= 0)
	{
		s_scenario_styles_view *scenario = (s_scenario_styles_view *)g_scenario;
		if (style_index < scenario->style_count)
		{
			s_scenario_style_entry *style = &scenario->styles[style_index];
			if (style->tag_index != NONE)
				result = g_tag_instances[style->tag_index & 0xffff].bytes;
		}
	}

	return result;
}

// A script override takes precedence over the squad's order.
// The volatile read matches the original's code.
// @retail 0x272a00
void *actor_get_style(long actor_index)
{
	void *result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->first_command_script_index != NONE)
	{
		s_command_script_style_view *script = (s_command_script_style_view *)(g_command_scripts->data + (actor->first_command_script_index & 0xffff) * sizeof(s_command_script_style_view));
		if (script->has_style_override)
		{
			result = g_tag_instances[script->style_tag_index & 0xffff].bytes;
			if (result)
				return result;
		}
	}

	if (actor->squad_index != NONE)
	{
		s_squad_style_view *squad = (s_squad_style_view *)(g_squads->data + (actor->squad_index & 0xffff) * sizeof(s_squad_style_view));
		short order_index = *(volatile short *)&squad->order_index;
		if (order_index != NONE)
		{
			s_scenario_order_style *order = (s_scenario_order_style *)(((s_scenario_styles_view *)g_scenario)->order_data + order_index * 0x7c);
			if (order)
				return scenario_order_get_style(order);
		}
	}

	return result;
}

// Returns the default index of the actor's style, or zero if it has none.
// @retail 0x272ab0
short actor_get_style_default_index(long actor_index)
{
	short result = 0;
	s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);

	if (style)
		result = style->default_index;

	return result;
}

// Selects the weapon range pair. Indices 1 and 2 select alternate ranges and all others use the base pair.
// @retail 0x272ad0
short ai_style_weapon_range_index(s_ai_style const *style)
{
	if (style->block_indices[9] <= 0)
		return style->default_index;

	return style->block_indices[9] - 1;
}
