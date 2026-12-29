/* An actor's style, a tag that selects entries in its character settings and its weapon range and limits its
   behaviors and path links, the jumps, climbs and other ways between two patches of ground.
   Start at actor_find_style. */

#ifndef ACTOR_STYLES_H
#define ACTOR_STYLES_H

#include "layout_checks.h"

struct s_scenario_order;

enum
{
	_style_weapon_range_block = 9,
	k_actor_style_choice_count = 11
};

/* These are the zero-based results of ai_style_weapon_range_index. Positive choices stored
   in the style are one higher. Any other result leaves the default weapon range. */
enum e_weapon_range_override
{
	_weapon_range_first_override = 1,
	_weapon_range_second_override = 2
};

/* The style tag selects character settings and a weapon range. It also limits the actor's behaviors and the
   types of path links it can use. Choices count from one.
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
	byte unknown33[0x38 - 0x33];
	/* One bit per allowed behavior type. The files that use them have views of their own: s_style_type_mask
	   in actor_behavior_choice.cpp and s_style_mask in squad_management.cpp. */
	byte allowed_behavior_bits[0x4c - 0x38];
	long path_link_mask_count;
	long *path_link_masks; /* Only the first counts. Its bit 0 allows path links of type 1, bit 1 type 2 and so on
	                          (e_pathfinding_link_type). */
};
CHECK_OFFSET(s_ai_style, minimum_alertness_index, 0x20);
CHECK_OFFSET(s_ai_style, default_index, 0x24);
CHECK_OFFSET(s_ai_style, block_indices, 0x28);
CHECK_OFFSET(s_ai_style, allowed_behavior_bits, 0x38);
CHECK_OFFSET(s_ai_style, path_link_mask_count, 0x4c);
CHECK_OFFSET(s_ai_style, path_link_masks, 0x50);

/* Returns the order's style tag or NULL for a missing or out-of-range style. */
s_ai_style *scenario_order_get_style(s_scenario_order *order);

/* Return the actor's style from its command script or squad order.
   A script override takes precedence if its tag resolves. Return NULL if neither supplies a style. */
s_ai_style *actor_find_style(long actor_index);

/* Returns the style's zero-based default choice for character settings.
   Returns zero when the actor has no style. */
short actor_get_style_default_index(long actor_index);

/* Return the zero-based weapon range choice, one of e_weapon_range_override or any other value for the default
   range. A zero or negative choice in the style uses the style default. */
short ai_style_weapon_range_index(s_ai_style const *style);

#endif
