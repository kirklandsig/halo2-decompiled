/* An actor's style selects entries in its character settings. */

#ifndef ACTOR_STYLES_H
#define ACTOR_STYLES_H

#include "layout_checks.h"

struct s_squad_style_view
{
	byte unknown00[0x2a];
	short order_index;
	byte unknown2c[0x98 - 0x2c];
};

/* An order names a style by its index in the scenario. */
struct s_scenario_order_style
{
	byte unknown00[0x20];
	short style_index;
	byte unknown22[0x7c - 0x22];
};

// Character blocks use default_index for zero and subtract one from any other choice.
// The weapon range lookup also uses the default for negative choices.
struct s_ai_style
{
	byte unknown00[0x20];
	short minimum_alertness_index;
	byte unknown22[2];
	short default_index;
	byte unknown26[0x28 - 0x26];
	char block_indices[11];
};
CHECK_OFFSET(s_ai_style, minimum_alertness_index, 0x20);
CHECK_OFFSET(s_ai_style, default_index, 0x24);

/* The two tag lookups return NULL if there is no style. */
void *scenario_order_get_style(s_scenario_order_style *order);
void *actor_get_style(long actor_index);
short actor_get_style_default_index(long actor_index);
short ai_style_weapon_range_index(s_ai_style const *style);

#endif
