/* In vehicle_enter, actors choose a vehicle and reserve seats together. Three triggers can start it.
   vehicle_seek chooses a nearby vehicle and requests a flip if it is overturned.
   player_vehicle looks for a free seat in a nonhostile player's vehicle.
   vehicle_reentry looks for the vehicle the actor left overturned once it is upright again.
   The driver can bring the vehicle and its riders into the same squad. Other triggers let drivers patrol,
   travel to squad areas or crouch under fire.
   The functions below also answer questions about vehicles and seats for other files, such as who steers,
   which seat an actor can take and how well it can reach that seat. */

#ifndef ACTOR_BEHAVIOR_VEHICLE_ENTER_H
#define ACTOR_BEHAVIOR_VEHICLE_ENTER_H

#include "real_math_types.h"
#include "layout_checks.h"

/* Where an actor enters a seat and how well it can reach it. actor_score_seat_approach fills this in.
   Ordinary seat searches favor the highest score but can reject a lone eligible seat.
   Boarding searches halve the score of a seat without a designated target before comparing scores.
   The approach point is the start of the entry animation, even when the score uses the distance
   to the seat marker. The entry direction points horizontally from the start to the marker.
   If that offset is too short to normalize, the actor keeps its forward direction.
   The horizontal dot product compares the actor's forward vector with the entry direction. It must
   exceed 0.6 for facing.
   near_and_facing_toward_entry requires a positive dot product and a distance under 1.1 units.
   close requires only a distance under 0.4 units. */
struct s_seat_approach_result
{
	point3f point;
	vector3f direction;
	real score;
	bool close;
	bool facing;
	bool near_and_facing_toward_entry;
};
CHECK_OFFSET(s_seat_approach_result, score, 0x18);
CHECK_SIZE(s_seat_approach_result, 0x20);

struct s_slot_trigger_handler;
struct s_slot_joint_action_handler_unpadded;

extern s_slot_trigger_handler g_actor_behavior_vehicle_patrol;
extern s_slot_trigger_handler g_actor_behavior_vehicle_area;
extern s_slot_trigger_handler g_actor_behavior_vehicle_crouch;
extern s_slot_trigger_handler g_actor_behavior_player_vehicle;
extern s_slot_trigger_handler g_actor_behavior_vehicle_reentry;
extern s_slot_trigger_handler g_actor_behavior_vehicle_seek;
extern s_slot_joint_action_handler_unpadded g_actor_behavior_vehicle_enter;

/* Returns the index of the outermost vehicle in the object's chain of vehicle parents.
   The search stops at the first parent that is not a vehicle. It returns the vehicle itself
   if no vehicle carries it, or NONE if the starting object is not a vehicle. */
long __fastcall vehicle_get_outermost(long object_index);

/* Returns the index of the first steering seat in the combined list for the outermost vehicle
   and the units its model variant attaches to it. Pass a vehicle as object_index.
   The combined index can differ from the seat's index on its owner.
   If supplied, seat_object_index receives the owner. Both indices are NONE if no steering seat is found. */
short __fastcall vehicle_find_driver_seat(long object_index, long *seat_object_index);

/* Returns the index of the unit in the vehicle's first steering seat, or NONE if the lookup finds nobody.
   The lookup uses the combined seat index returned above on the seat's owner.
   On an attached unit this can miss the driver or find another occupant. */
long __fastcall vehicle_get_steering_unit(long object_index);

/* Returns true for a blocked or reserved seat or during the actor's delay before reentering that seat.
   The blocked and reserved masks apply only to vehicle seats numbered 0 through 31 on their owner.
   ignore_reserved skips only the actor reservation mask. Actors with a team not hostile to the
   player team also honor a player's temporary reservation. */
bool __fastcall actor_vehicle_seat_is_reserved(
	long actor_index, long object_index, short seat_index, bool ignore_reserved);

/* Returns true if the seat is empty, fits the actor's unit and passes the reservation checks above. */
bool __fastcall actor_can_take_seat(
	long actor_index, long object_index, short seat_index, bool ignore_reserved);

/* Finds the first player-controlled biped attached directly to the vehicle. Returns the player and writes
   the biped to rider_index if supplied. Both indices are NONE if no player rides there. */
long __fastcall vehicle_find_player_rider(long object_index, long *rider_index);

/* Returns true if the vehicle is an unattached fixed gun that can face the specified target.
   Pass the actor's record of the target as prop_ref_index. NONE gives false.
   Unless the gun ignores yaw, the last weapon seat sets the yaw limits, excluding the minimum
   and including the maximum. A missing weapon seat or undefined horizontal bearing passes. */
bool __fastcall vehicle_gun_can_face_prop(long object_index, long prop_ref_index);

/* Returns true if the actor can take the seat and has an entry animation for it.
   On success the optional result gives the approach and score. The distance is horizontal to the
   nearer of the entry point and marker, or 3D to the entry point if use_3d_distance is set. The score is
   10 / (distance + 1), plus 200 for a weapon and 50 for AI steering unless that bonus is disabled. */
bool __fastcall actor_score_seat_approach(
	long actor_index, long object_index, short seat_index, bool ignore_steering_bonus, bool ignore_reserved,
	bool use_3d_distance, s_seat_approach_result *out);

/* Updates squad membership, clears the last seat and crouch request and sets the exit timer
   to ten seconds on entry. Does nothing while AI is inactive.
   A passenger without a driver skips squad changes. A passenger ordered out of a hostile squad's
   vehicle skips the ordinary seat entry callout. */
void __stdcall ai_actor_vehicle_entered(long vehicle_index, long actor_index);

#endif
