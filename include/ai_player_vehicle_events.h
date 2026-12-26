/* Updates player seat reservations and requests dialogue when a driver's vehicle lands or tips over. */

#ifndef AI_PLAYER_VEHICLE_EVENTS_H
#define AI_PLAYER_VEHICLE_EVENTS_H

/* The seat timer counts down only when the player's center is at least 3 units beyond the vehicle's
   bounding sphere. A landing line requires more than a second airborne, fewer than 128 airborne
   ticks and a tilt under 45 degrees. Once queued, the overturn line waits for the player to leave
   the vehicle before it can be requested again. */
void __fastcall ai_players_update_vehicles();

#endif
