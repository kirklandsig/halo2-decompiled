/* The vehicle object type creates and places vehicles and updates their controls, physics and animations
   each tick. A vehicle tag holds the settings shared by vehicles of one kind.
   This interface also covers ground contact, seat reservations, driving and the vehicles
   that prevent a checkpoint. */

#ifndef VEHICLES_H
#define VEHICLES_H

#include "base_definitions.h"

struct s_vehicle_physics_state;
struct s_query_batch_result;
union point3f;
union vector3f;
struct point2f;
struct s_vehicle_type_definition_view;

extern vector3f *g_real_math_right3d;
extern point2f *g_real_math_zero_vector2d;
extern s_vehicle_type_definition_view g_object_type_vehicle;

/* Returns whether a control keeps the vehicle's physics awake: drive, steering, driver, gunner or slide, as far as
   the tag says that each can prevent sleep. */
bool __fastcall vehicle_has_active_controls(long vehicle_index);

/* Updates a contact from the result of its collision query. It first resets the contact to world up, default material
   and no compression. A miss leaves its velocity and contact handle unchanged.
   A hit copies the surface velocity, normal and material and clears the handle.
   Compression is the radius minus result->distance, clamped to 0.001 through radius in world units. */
void __fastcall vehicle_apply_contact_result(
	s_vehicle_physics_state *state, long contact_index, s_query_batch_result const *result);

/* True if the tag tells actors to avoid the vehicle. */
bool __fastcall vehicle_is_ai_collision_hazard(long vehicle_index);

/* Turns fixed motion on or off, which skips the vehicle's usual drive physics. A change rebuilds the bodies if the
   vehicle has a physics component. Ignores a vehicle index of NONE. */
void __fastcall vehicle_set_fixed_motion(long vehicle_index, bool fixed_motion);

/* Finds the point, surface, pathfinding sector, object and BSP key of the ground beneath the vehicle.
   For an object hit, the BSP key identifies the part of the collision model that the ray hits.
   Its low byte selects the object's node.
   All outputs are optional. Differential drive, wheel drive, skating and no-drive vehicles trace down at most once
   per tick. A miss returns the vehicle position and NONE for the indices. Later calls that tick read the unchanged
   cache, which can still hold the whole hit of an earlier tick.
   Hover and flight always return the vehicle position and NONE for the indices. */
void __fastcall vehicle_get_ground_location(
	long vehicle_index, long *surface_index, long *sector_index, point3f *point, long *object_index,
	long *bsp_key);

/* Returns true if the game can try to move the vehicle along with its player. Only the no-drive type
   is excluded. */
bool __fastcall vehicle_can_relocate_with_player(long vehicle_index);

/* Returns whether the vehicle can no longer drive because its body is depleted. That holds only for flight and
   for skating with a specific_type of 1 (vehicle_tag_definition.h). */
bool __fastcall vehicle_is_disabled_by_damage(long vehicle_index);

/* True while a trick is selected and its timer is short of its duration. */
bool __fastcall vehicle_is_performing_trick(long vehicle_index);

/* Actors can reserve the first 32 seats of a vehicle, which keeps one bit for each. */
enum { k_seat_reservation_bits = 32 };

/* Sets or clears an actor's seat reservation and returns true if the seat index is 0 through 31.
   Other indices return false and leave the reservations unchanged. */
bool __stdcall vehicle_set_seat_reservation(long vehicle_index, long seat_index, bool reserved);

/* Returns the requested parking brake strength from 0 to 1. It starts to rise after 0.45 seconds
   of idle time and reaches 1 another 0.8 seconds later. With a driver at 1.75 units per second
   or more, it returns zero. The physics step applies the brake only if the ground contacts can hold. */
real __fastcall vehicle_get_parking_brake_strength(long vehicle_index);

/* Returns true if a vehicle moving at least 1 unit per second is less than ten units from a player on foot.
   Such a vehicle blocks a checkpoint. Writes the first matching index only on success. */
bool __stdcall vehicle_find_moving_near_player(long *vehicle_index);

/* Returns true if a wreck with delayed damage pending is less than ten units from a player's unit.
   Such a wreck blocks checkpoint_can_save. Skips that unit's parent and writes the first matching
   index only on success. */
bool __stdcall vehicle_find_wreck_pending_damage(long *vehicle_index);

/* Scales the change in velocity from gravity by the tag's lift. Does nothing without driver power.
   On differential or wheel drive, the vehicle counts contacts that touch the ground without sliding.
   If they form a majority and gravity pulls against the vehicle's up axis, only 45 percent of the
   component perpendicular to that axis remains. In boosted flight the whole change also scales by
   one minus the absolute throttle. */
void __fastcall vehicle_scale_gravity(long vehicle_index, vector3f *gravity_change);

#endif
