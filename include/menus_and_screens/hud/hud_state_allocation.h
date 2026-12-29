/* Reserves game state memory for the local players' HUD messages and prompts and the countdown they share.
   hud_reset_for_map clears this block. */

#ifndef HUD_STATE_ALLOCATION_H
#define HUD_STATE_ALLOCATION_H

void __fastcall hud_state_allocate(void);

#endif
