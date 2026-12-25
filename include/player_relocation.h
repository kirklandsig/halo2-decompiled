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

#endif
