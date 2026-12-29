/* The HUD keeps messages, waypoints and motion sensor readings in the game state. */

#ifndef HUD_H
#define HUD_H

void __fastcall hud_allocate_all_state(void);

/* Load the map's HUD settings and clear waypoints, messages and sensor readings.
   Messages start enabled and tutorials start disabled. */
void __fastcall hud_reset_for_map(void);

/* Sample the motion sensor, update the HUD and restart message numbering for this tick.
   Waypoint visibility still updates when the message display is off. */
void __fastcall hud_tick_all_players(void);

#endif
