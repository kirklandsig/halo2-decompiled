/* The vehicle object type creates and places vehicles and updates their controls, physics and animations
   each tick. */

#ifndef VEHICLES_H
#define VEHICLES_H

#include "base_definitions.h"

struct s_vehicle_physics_state;
struct s_vehicle_contact_result;
union point3f;
union vector3f;
struct point2f;
struct s_vehicle_type_definition_view;

/* Whether a control that the definition names keeps the vehicle's physics awake. */
bool __fastcall vehicle_has_active_controls(long vehicle_index);

/* Resets the normal, material and compression. A hit also supplies the surface type and velocity and sets
   compression to the remaining travel, with a minimum of 0.001. */
void __fastcall vehicle_apply_contact_result(
	s_vehicle_physics_state *state, long index, s_vehicle_contact_result const *result);

/* Whether the definition marks the vehicle as one that AI actors keep out of the way of. */
bool __fastcall vehicle_is_ai_collision_hazard(long vehicle_index);

/* Turns the fixed motion of a vehicle on or off; while it is on, the update leaves out the physics of the
   vehicle's type. A change builds the physics bodies again. */
void __fastcall vehicle_set_fixed_motion(long vehicle_index, bool set);

/* Types 0, 1, 4 and 6 cast a downward ray at most once per tick. */
void __fastcall vehicle_get_ground_location(
	long vehicle_index, long *location, long *sector_index, point3f *point, long *object_index,
	long *node_index);

/* Whether the vehicle can be moved together with a player: any but a type 6 vehicle, which does not drive. */
bool __fastcall vehicle_can_relocate_with_player(long vehicle_index);

bool __fastcall vehicle_is_disabled_by_damage(long vehicle_index);
bool __fastcall vehicle_is_performing_trick(long vehicle_index);

/* Marks one of the vehicle's seats as reserved by an actor, or free again. Returns false for a seat
   outside 0 to 31. */
bool __stdcall vehicle_set_seat_reservation(long vehicle_index, long bit, bool set);

/* Returns how firmly the parking brake holds, 0 to 1. It sets in after 0.45 seconds without use and holds
   fully 0.8 seconds later, but not with a driver at 1.75 units per second or more. */
real __fastcall vehicle_get_parking_brake_strength(long vehicle_index);

/* Finds the first vehicle less than ten units from a player on foot with a vehicle speed of at least 1
   unit per second. Such a vehicle blocks checkpoint_can_save. */
bool __stdcall vehicle_find_moving_near_player(long *vehicle_index);

/* A wreck with delayed damage pending blocks checkpoint_can_save if it is less than ten units from a
   player's unit. The search skips that unit's own parent vehicle. */
bool __stdcall vehicle_find_wreck_pending_damage(long *vehicle_index);

/* With driver power, scales gravity by the definition. */
void __fastcall vehicle_scale_impulse(long vehicle_index, vector3f *impulse);

extern vector3f *g_real_math_right3d;
extern point2f *g_real_math_zero_vector2d;
extern s_vehicle_type_definition_view g_object_type_vehicle;

#endif
