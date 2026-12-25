/* The HUD keeps messages, waypoints and motion sensor readings in the game state. */

#ifndef HUD_H
#define HUD_H

void __fastcall hud_allocate_all_state(void);

/* Interface slot 6 supplies the map's HUD settings. The reset marks all four waypoint slots per player as
   free and clears the previous map's messages and sensor readings. */
void __fastcall hud_reset_for_map(void);

/* The sequence starts over once per tick for all four local players. Waypoint visibility still updates
   when the message display is off. */
void __fastcall hud_tick_all_players(void);

#endif
