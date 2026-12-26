/* The vehicle object type creates and places vehicles and updates their controls, physics and animations
   each tick. */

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

/* Tests the drive, steering, driver, gunner and slide controls that the tag says can prevent sleep. */
bool __fastcall vehicle_has_active_controls(long vehicle_index);

/* Resets the contact to world up, default material and no compression. A miss leaves its velocity
   and contact handle unchanged. A hit copies the surface velocity, normal and material and clears
   the handle. Compression is the radius minus result->fraction, clamped to 0.001 through radius in world units. */
void __fastcall vehicle_apply_contact_result(
	s_vehicle_physics_state *state, long contact_index, s_query_batch_result const *result);

/* True if the tag tells actors to avoid the vehicle. */
bool __fastcall vehicle_is_ai_collision_hazard(long vehicle_index);

/* Fixed motion skips the vehicle's usual drive physics. A change rebuilds the bodies if the vehicle
   has a physics component. Ignores a vehicle index of NONE. */
void __fastcall vehicle_set_fixed_motion(long vehicle_index, bool fixed_motion);

/* All outputs are optional. Differential drive, wheel drive, skating and no-drive vehicles trace
   down once per tick. A miss returns the vehicle position and NONE for the indices. Later calls
   that tick read the unchanged cache. Hover and flight always return the vehicle position and NONE. */
void __fastcall vehicle_get_ground_location(
	long vehicle_index, long *surface_index, long *sector_index, point3f *point, long *object_index,
	long *bsp_key);

/* Only vehicles of the no-drive type stay behind when the player relocates. */
bool __fastcall vehicle_can_relocate_with_player(long vehicle_index);

/* Body depletion disables flight and slope-sensitive skating. */
bool __fastcall vehicle_is_disabled_by_damage(long vehicle_index);

/* True while a trick is selected and its timer is short of its duration. */
bool __fastcall vehicle_is_performing_trick(long vehicle_index);

/* Marks one of the vehicle's seats as reserved by an actor, or free again. Returns false for a seat
   outside 0 to 31. */
bool __stdcall vehicle_set_seat_reservation(long vehicle_index, long seat_index, bool reserved);

/* Returns how firmly the parking brake holds, 0 to 1. It sets in after 0.45 seconds of idle time and holds
   fully 0.8 seconds later, but not with a driver at 1.75 units per second or more. */
real __fastcall vehicle_get_parking_brake_strength(long vehicle_index);

/* Finds the first vehicle less than ten units from a player on foot with a vehicle speed of at least 1
   unit per second. Writes its index only on success, which blocks a checkpoint. */
bool __stdcall vehicle_find_moving_near_player(long *vehicle_index);

/* A wreck with delayed damage pending blocks checkpoint_can_save if it is less than ten units from a
   player's unit. Skips that unit's parent and writes the first matching index only on success. */
bool __stdcall vehicle_find_wreck_pending_damage(long *vehicle_index);

/* Does nothing without driver power. Otherwise scales the change in velocity from gravity by the tag's lift.
   On differential or wheel drive, if most contacts grip and gravity pulls against the vehicle's
   up axis, only 45 percent of the component perpendicular to that axis remains. In boosted flight
   the whole change also scales by one minus the absolute throttle. */
void __fastcall vehicle_scale_gravity(long vehicle_index, vector3f *gravity_change);

#endif
