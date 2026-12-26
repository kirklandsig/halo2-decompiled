/* Moves players to other places in the level: to a teammate when they respawn and to the others after a
   BSP switch. */

#ifndef PLAYER_RELOCATION_H
#define PLAYER_RELOCATION_H

#include "base_definitions.h"
#include "layout_checks.h"

// The late player update consumes this request after the move succeeds.
enum { k_player_teleport_effect = 0x2000 };

/* The first pair of flags translates the players together. The second pair gives
   places to regroup after the switch. */
struct s_bsp_switch_trigger
{
	short trigger_volume_index;
	short source_bsp_index;
	short destination_bsp_index;
	short origin_flag_index;
	short destination_flag_index;
	short regroup_flag_index;
	short alternate_flag_index;
};
CHECK_SIZE(s_bsp_switch_trigger, 0xe);
CHECK_OFFSET(s_bsp_switch_trigger, trigger_volume_index, 0);
CHECK_OFFSET(s_bsp_switch_trigger, source_bsp_index, 2);
CHECK_OFFSET(s_bsp_switch_trigger, destination_bsp_index, 4);
CHECK_OFFSET(s_bsp_switch_trigger, origin_flag_index, 6);
CHECK_OFFSET(s_bsp_switch_trigger, destination_flag_index, 8);
CHECK_OFFSET(s_bsp_switch_trigger, regroup_flag_index, 0xa);
CHECK_OFFSET(s_bsp_switch_trigger, alternate_flag_index, 0xc);

union point3f;

/* Requests an immediate exit if the biped has a parent. */
bool __fastcall player_teleport_biped(long player_index, long target_index, point3f const *position);

/* After a BSP switch, leaves riders on the target's root object in place. */
void __stdcall player_relocate_on_bsp_switch(
	long player_index, long target_index, point3f const *position, point3f const *alternate);

#endif
