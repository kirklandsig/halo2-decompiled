/* Moves players to other places in the level: to a teammate when they respawn and to the others after a
   BSP switch. */

#ifndef PLAYER_RELOCATION_H
#define PLAYER_RELOCATION_H

#include "base_definitions.h"
#include "layout_checks.h"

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

#if GAME_BUILD
/* For a campaign of three or four players on one screen, whose levels are made for two (campaign_players.h). */
long campaign_find_unit_to_start_beside(long player_index);
bool campaign_start_beside_teammate(long player_index);
void campaign_release_kept_unit(long player_index);
bool campaign_list_player_units(long list_index);
long campaign_script_partner(long unit_index);
void campaign_players_wait_for_rider(long rider_index);
bool campaign_all_players_ride();
void campaign_players_follow_placed_unit(long unit_index);
void campaign_players_hide_with_unit(long unit_index, bool hidden);
#endif

#endif
