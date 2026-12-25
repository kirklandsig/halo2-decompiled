/* The HUD keeps messages, waypoints and motion sensor readings in the game state. */

#ifndef HUD_H
#define HUD_H

void __fastcall hud_allocate_all_state(void);

/* Finds the map's HUD settings, marks all waypoint slots as free and clears the previous map's messages and
   sensor readings. */
void __fastcall hud_reset_for_map(void);

/* Runs the HUD of all local players for one tick. Waypoint visibility still updates when the message display is
   off. */
void __fastcall hud_tick_all_players(void);

#endif
