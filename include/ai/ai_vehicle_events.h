/* Tracks seats, squads and turret crews as riders enter and leave vehicles. Every function here
   does nothing while AI is inactive. */

#ifndef AI_VEHICLE_EVENTS_H
#define AI_VEHICLE_EVENTS_H

/* Requests a line when the actor begins to get out of its vehicle. */
void __fastcall ai_actor_vehicle_exit_started(long actor_index);

/* Clears the player's reservation on entry. Only an occupied seat without the boarding flag prompts a
   request for dialogue. */
void __fastcall ai_player_vehicle_entered(long player_index, long vehicle_index);

/* When the player leaves a seat, reserve it for ten seconds. Actors on a team that is not hostile to the player
   team do not take it. The timer runs only when the player's center is at least
   three units beyond the vehicle's bounding sphere. Actors still aboard start with two seconds
   of attention to the player already accumulated. Once a driver on such a team has more than two seconds,
   halting for the player gets high priority. */
void __fastcall ai_player_vehicle_exited(long player_index, long vehicle_index, long seat_index);

/* Remember the seat and vehicle for 15 seconds and clear crouch. The actor can rejoin its old squad,
   stay with the vehicle's squad or wait ten seconds for reassignment. */
void __fastcall ai_actor_vehicle_exited(long actor_index, long vehicle_index, long seat_index);

/* Creates and activates actors on the driver's team for mounted turrets with a turret character,
   replacing any on another team. Releases them when there is no driver. */
void __fastcall ai_vehicle_driver_changed(long object_index);

#endif
