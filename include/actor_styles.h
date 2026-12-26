/* An actor's style selects entries in its character settings. */

#ifndef ACTOR_STYLES_H
#define ACTOR_STYLES_H

#include "layout_checks.h"

enum
{
	k_actor_style_choice_count = 11
};

/* The squad in g_squads supplies the actor's current order, or NONE. */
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

/* The style tag selects character settings and a weapon range. Choices count from one.
   Zero uses the zero-based default_index. The weapon range in slot 9 also treats negative
   choices as the default. */
struct s_ai_style
{
	byte unknown00[0x20];
	short minimum_alertness_index; /* Index into g_actor_style_minimum_alertness_table. */
	byte unknown22[2];
	short default_index;
	byte unknown26[0x28 - 0x26];
	/* In order: crouch, evasion, cover, tracking, search, retreat, melee, wait, idle animation,
	   weapon range and swarm. */
	char block_indices[k_actor_style_choice_count];
};
CHECK_OFFSET(s_ai_style, minimum_alertness_index, 0x20);
CHECK_OFFSET(s_ai_style, default_index, 0x24);

/* Returns the order's style tag or NULL for a missing or out-of-range style. */
void *scenario_order_get_style(s_scenario_order_style *order);

/* Prefer the command script's override to the squad order. Return NULL if neither supplies a style. */
void *actor_get_style(long actor_index);

/* Returns zero when the actor has no style. */
short actor_get_style_default_index(long actor_index);

/* Return the zero-based weapon range choice. A zero or negative choice uses the style default. */
short ai_style_weapon_range_index(s_ai_style const *style);

#endif
