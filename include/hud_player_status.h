/* Builds the HUD for one local player from the unit, its seat and its weapons. */

#ifndef HUD_PLAYER_STATUS_H
#define HUD_PLAYER_STATUS_H

#include "base_definitions.h"

/* Fills in the s_hud_player_status of a local player. A missing layout stays at NONE. Multiplayer uses the
   second unit and seat layouts when available. */
void __fastcall hud_player_status_build(byte *status_data, long local_player_index);

#endif
