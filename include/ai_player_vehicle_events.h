/* Updates player seat reservations and requests dialogue when a driver's vehicle lands or tips over. */

#ifndef AI_PLAYER_VEHICLE_EVENTS_H
#define AI_PLAYER_VEHICLE_EVENTS_H

/* The seat timer counts down only when the player's center is at least 3 units beyond the vehicle's
   bounding sphere. */
void __fastcall ai_players_update_vehicles();

#endif
