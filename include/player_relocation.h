/* Regrouping players after a change of level geometry and placing a biped near a teammate. */

#ifndef PLAYER_RELOCATION_H
#define PLAYER_RELOCATION_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The late player update consumes this request after a successful move. */
enum { k_player_teleport_effect = 0x2000 };

/* A switch volume in the scenario. The first pair of cutscene flags moves the group together.
   The other two give optional destinations for players who need to regroup. */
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

/* Requests an immediate exit for a rider. Searches around an attached target's root. Otherwise
   tries just above position, ignoring target_index (which may be NONE). Returns false without
   a biped, if placement fails or if the destination would trigger another switch. */
bool __fastcall player_teleport_biped(long player_index, long target_index, point3f const *position);

/* Leaves riders on the target's root in place. Other riders try to bring an eligible vehicle to
   alternate if supplied, then request an exit if still unmoved. Failed placement on foot near
   the target or at position requests an immediate respawn. A player without a unit stays put. */
void __stdcall player_relocate_on_bsp_switch(
	long player_index, long target_index, point3f const *position, point3f const *alternate);

#endif
