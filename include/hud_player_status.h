/* The HUD gathers one local player's unit, seat and weapon readings, multiplayer scores
   and the audible player with the shortest current stretch of speech lasting at least four ticks. */

#ifndef HUD_PLAYER_STATUS_H
#define HUD_PLAYER_STATUS_H

#include "base_definitions.h"

struct s_hud_player_status;

/* Clears the status and sets missing layouts to NONE. A player without a unit
   can still have a score display. Multiplayer prefers the second unit and seat layouts when present. */
void __fastcall hud_player_status_build(s_hud_player_status *status, long local_player_index);

#endif
