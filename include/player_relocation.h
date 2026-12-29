/* Regrouping players after a change of level geometry and placing a biped near a teammate.
   A BSP is one part of the level's geometry, and only one is loaded at a time. The root of an object is the
   top of its chain of parents, such as the vehicle for its driver, or the object itself without a parent. */

#ifndef PLAYER_RELOCATION_H
#define PLAYER_RELOCATION_H

#include "base_definitions.h"
#include "layout_checks.h"

/* A bit of s_player_datum::flags_word that requests the teleport effect after a successful move.
   players_late_update tries the effect once and clears the bit. */
enum { k_player_teleport_effect = 0x2000 };

/* A volume in the scenario that switches from one BSP to another when a player enters it. A cutscene flag
   is a placed point in the scenario with a world position and facing direction (s_cutscene_flag in
   cutscene_points.h). The origin and destination flags move the group together.
   The regroup and alternate flags give optional destinations
   for players who need to regroup. */
struct s_bsp_switch_trigger
{
	short trigger_volume_index;
	short source_bsp_index;
	short destination_bsp_index;
	short origin_flag_index;  /* NONE uses the corner of the trigger volume. */
	short destination_flag_index;  /* NONE skips the group move. */
	short regroup_flag_index;  /* Destination on foot, or NONE. */
	short alternate_flag_index;  /* Destination for vehicles, or NONE. */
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

/* Returns true if it places the player's biped at a clear spot that passes the BSP switch check.
   Requests an immediate exit for a rider. The caller must supply a position even for an attached
   target. For an attached target the search starts around its root.
   For a player on foot it first requires a clear path from that root, then tries again without
   the path check. For an unattached target the search starts just above position and requires
   a clear path from the target for a player on foot. With NONE it starts just above position
   without a path check.
   After a move with a target the player faces the way the target's root does.
   Returns false without a biped, if no spot is clear or if the spot would trigger another switch.
   A failed move can leave the player without a unit until the next respawn. */
bool __fastcall player_teleport_biped(long player_index, long target_object_index, point3f const *position);

/* Regroups the player with the target after a BSP switch. Riders on the target's root stay in place.
   Other riders try to bring an eligible vehicle to alternate if supplied. If they do not move,
   they request an exit. After failed vehicle placement, only the port keeps the unit for a retry
   on foot. The console gives up the unit before requesting the exit.
   Failed placement on foot near the target or at position requests an immediate respawn.
   A player without a unit stays put. */
void __stdcall player_relocate_on_bsp_switch(
	long player_index, long target_object_index, point3f const *position, point3f const *alternate);

#endif
