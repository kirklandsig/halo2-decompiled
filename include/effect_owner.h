/* Effects carry the player, object and team credited for what they cause, including a push from a blast. */

#ifndef EFFECT_OWNER_H
#define EFFECT_OWNER_H

#include "layout_checks.h"

/* Effects take the player, object and team of s_damage_owner without its separate slot view.
   Each missing index or team is NONE.
   This is the credit in s_damage_owner without its separate access to the low player word. */
struct s_effect_owner
{
	long player_index;
	long object_index;
	short team;
};
CHECK_SIZE(s_effect_owner, 0xc);
CHECK_OFFSET(s_effect_owner, player_index, 0x0);
CHECK_OFFSET(s_effect_owner, object_index, 0x4);
CHECK_OFFSET(s_effect_owner, team, 0x8);

#endif
