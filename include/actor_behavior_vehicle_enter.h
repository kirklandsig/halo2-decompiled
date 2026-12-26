/* Behavior 0x4c takes one actor or several members of a clump to the seats of a vehicle. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_ENTER_H
#define ACTOR_BEHAVIOR_VEHICLE_ENTER_H

struct s_seat_approach_result;
struct s_slot_handler_0;
struct s_slot_handler_2x_6c;

/* The outermost vehicle that carries the vehicle, or the vehicle itself. NONE if the object is not a
   vehicle. */
long __fastcall vehicle_get_outermost(long object_index);

/* Finds the first seat that can steer, among the seats of the outermost vehicle and of the units attached
   to it. Returns the index in the combined list and gives the owning object. Both are NONE on failure. */
short __fastcall vehicle_find_driver_seat(long object_index, long *seat_object_index);

/* Returns the unit in the vehicle's driver seat, or NONE. */
long __fastcall vehicle_get_steering_unit(long object_index);

/* Checks blocked seats and the actor's own reentry delay. Only actors with a team that is not hostile to
   the player team honor a player's temporary reservation. ignore_reserved skips only the actor reservation mask. */
bool __fastcall actor_vehicle_seat_is_reserved(
	long actor_index, long object_index, short seat_index, bool ignore_reserved);

bool __fastcall actor_can_take_seat(
	long actor_index, long object_index, short seat_index, bool ignore_reserved);

/* The player who rides in the vehicle, or NONE. rider_index receives that player's unit. */
long __fastcall vehicle_find_player_rider(long object_index, long *rider_index);

/* Only an unattached fixed gun can qualify. */
bool __fastcall vehicle_gun_can_face_prop(long object_index, long prop_ref_index);

/* Scores a usable seat with an entry animation at 10 / (distance + 1). */
bool __fastcall actor_score_seat_approach(
	long actor_index, long object_index, short seat_index, bool ignore_steering_bonus, bool ignore_reserved,
	bool vertical, s_seat_approach_result *out);

/* A passenger with no driver skips squad changes. */
void __stdcall ai_actor_vehicle_entered(long vehicle_index, long actor_index);

extern s_slot_handler_0 g_actor_behavior_vehicle_patrol;
extern s_slot_handler_0 g_actor_behavior_vehicle_area;
extern s_slot_handler_0 g_actor_behavior_vehicle_crouch;
extern s_slot_handler_0 g_actor_behavior_player_vehicle;
extern s_slot_handler_0 g_actor_behavior_vehicle_reentry;
extern s_slot_handler_0 g_actor_behavior_vehicle_seek;
extern s_slot_handler_2x_6c g_actor_behavior_vehicle_enter;

#endif
