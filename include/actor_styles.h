/* An actor's style selects entries in its character settings. */

#ifndef ACTOR_STYLES_H
#define ACTOR_STYLES_H

#include "layout_checks.h"

struct s_scenario_order;

enum
{
	_style_weapon_range_block = 9,
	k_actor_style_choice_count = 11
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
CHECK_OFFSET(s_ai_style, block_indices, 0x28);

/* Returns the order's style tag or NULL for a missing or out-of-range style. */
void *scenario_order_get_style(s_scenario_order *order);

/* Return the actor's style from its command script or squad order.
   A script override takes precedence if its tag resolves. Return NULL if neither supplies a style. */
void *actor_get_style(long actor_index);

/* Returns the style's zero-based default choice for character settings.
   Returns zero when the actor has no style. */
short actor_get_style_default_index(long actor_index);

/* Return the zero-based weapon range choice. A zero or negative choice uses the style default. */
short ai_style_weapon_range_index(s_ai_style const *style);

#endif
