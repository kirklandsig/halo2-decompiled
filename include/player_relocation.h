/* Moves players to other places in the level: to a teammate when they respawn and to the others after a
   BSP switch. */

#ifndef PLAYER_RELOCATION_H
#define PLAYER_RELOCATION_H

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
long campaign_script_partner(long unit_index);
void campaign_players_follow_placed_unit(long unit_index);
void campaign_players_hide_with_unit(long unit_index, bool hidden);
#endif

#endif
