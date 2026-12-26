/* Actors choose vehicles and reserve seats together. The driver can bring the vehicle and its riders into the
   same squad. Other triggers let drivers patrol, travel to squad areas or crouch under fire. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_ENTER_H
#define ACTOR_BEHAVIOR_VEHICLE_ENTER_H

struct s_seat_approach_result;
struct s_slot_handler_0;
struct s_slot_handler_2x_6c;

extern s_slot_handler_0 g_actor_behavior_vehicle_patrol;
extern s_slot_handler_0 g_actor_behavior_vehicle_area;
extern s_slot_handler_0 g_actor_behavior_vehicle_crouch;
extern s_slot_handler_0 g_actor_behavior_player_vehicle;
extern s_slot_handler_0 g_actor_behavior_vehicle_reentry;
extern s_slot_handler_0 g_actor_behavior_vehicle_seek;
extern s_slot_handler_2x_6c g_actor_behavior_vehicle_enter;

/* The outermost vehicle that carries the vehicle, or the vehicle itself. NONE if the object is not a
   vehicle. */
long __fastcall vehicle_get_outermost(long object_index);

/* Returns the first steering seat in the combined list for the outermost vehicle and its attached units. If
   supplied, seat_object_index receives the seat owner. Both indices are NONE on failure. */
short __fastcall vehicle_find_driver_seat(long object_index, long *seat_object_index);

/* Returns the unit in the vehicle's driver seat, or NONE. */
long __fastcall vehicle_get_steering_unit(long object_index);

/* Checks blocked seats and the actor's own reentry delay. Only actors with a team that is not hostile to
   the player team honor a player's temporary reservation. ignore_reserved skips only the actor reservation mask. */
bool __fastcall actor_vehicle_seat_is_reserved(
	long actor_index, long object_index, short seat_index, bool ignore_reserved);

/* True if the seat is empty, fits the actor's unit and passes the reservation checks above. */
bool __fastcall actor_can_take_seat(
	long actor_index, long object_index, short seat_index, bool ignore_reserved);

/* Finds the first player-controlled biped attached directly to the vehicle. Returns the player and writes
   the biped to rider_index if supplied. Both indices are NONE if no player rides there. */
long __fastcall vehicle_find_player_rider(long object_index, long *rider_index);

/* An unattached fixed gun needs a prop. Unless the gun ignores yaw, checks the last weapon seat, excluding
   its minimum angle and including its maximum. A missing seat or undefined bearing passes. */
bool __fastcall vehicle_gun_can_face_prop(long object_index, long prop_ref_index);

/* Returns false if the seat is unavailable or lacks an entry animation. On success the optional result
   gives the approach and score. Uses horizontal distance to the nearer of the entry point and marker,
   or 3D distance to the entry point if vertical. The score is 10 / (distance + 1), plus 200 for a weapon
   and 50 for AI steering unless that bonus is disabled. */
bool __fastcall actor_score_seat_approach(
	long actor_index, long object_index, short seat_index, bool ignore_steering_bonus, bool ignore_reserved,
	bool vertical, s_seat_approach_result *out);

/* With AI active, updates squad membership, announces ordinary seat entry, clears the last seat and crouch
   request and delays exit for ten seconds. A passenger without a driver skips squad changes. */
void __stdcall ai_actor_vehicle_entered(long vehicle_index, long actor_index);

#endif
