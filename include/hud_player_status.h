/* The HUD gathers one local player's unit, seat and weapon readings, multiplayer scores
   and the player to name as talking. Of the players heard from other machines, that is the one
   who began last. Speech counts once it has lasted 4 ticks without a break, up to 32766. */

#ifndef HUD_PLAYER_STATUS_H
#define HUD_PLAYER_STATUS_H

#include "base_definitions.h"

struct s_hud_player_status;

/* Fills status with what the HUD of a local player shows. Missing layouts stay at NONE. A player without a unit
   can still have a score display. Multiplayer prefers the second unit and seat layouts when present. */
void __fastcall hud_player_status_build(s_hud_player_status *status, long local_player_index);

#endif
