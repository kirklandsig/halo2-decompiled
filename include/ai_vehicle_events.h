/* Seat reservations, squad membership and control of mounted units when riders change. */

#ifndef AI_VEHICLE_EVENTS_H
#define AI_VEHICLE_EVENTS_H

/* Requests a line when the actor begins to get out of its vehicle. */
void __fastcall ai_actor_vehicle_exit_started(long actor_index);

/* Clears the player's reservation on entry. Only an occupied seat without the boarding flag prompts a
   request for dialogue. */
void __fastcall ai_player_vehicle_entered(long player_index, long vehicle_index);

/* Keeps the seat of a player who has got out for ten seconds, which run only while the player is away from
   the vehicle, and makes the actors still aboard pay attention to the player for two seconds. */
void __fastcall ai_player_vehicle_exited(long player_index, long vehicle_index, long seat_index);

/* On exit, remember the seat and vehicle for 15 seconds. */
void __fastcall ai_actor_vehicle_exited(long actor_index, long vehicle_index, long seat_index);

/* Keep the actors of mounted turrets on the driver's team. Release them when there is no driver. */
void __fastcall ai_vehicle_driver_changed(long object_index);

#endif
