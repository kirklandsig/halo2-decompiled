/* How a flying character moves: its velocity, which way it turns and banks, and how it rights itself after a fall. */

#ifndef CHARACTER_PHYSICS_FLIGHT_H
#define CHARACTER_PHYSICS_FLIGHT_H

#include "real_math_types.h"

struct s_motion_adjustment_result;
struct s_biped_movement_input;
struct s_flight_control_input;
struct s_flight_direction_result;
struct s_character_flight_recovery;

/* Scales the requested flight velocity and converts it to world space. The velocity changes by at most the
   acceleration times the tick duration. Each call also counts down one tick of flight recovery. */
void __stdcall character_physics_compute_flight_velocity(
	long *ticks, s_motion_adjustment_result *out, s_biped_movement_input const *state);

/* Chooses the direction of the flight animation from the stronger horizontal control. The result is 1 for idle,
   2 for right, 3 for left, 4 for forward and 5 for back. */
void __fastcall character_physics_select_flight_direction(
	s_flight_control_input const *input, s_flight_direction_result *result);

/* Gives a flying character 1.5 seconds to right itself after a fall, starting without angular velocity. */
void __fastcall character_physics_start_flight_recovery(s_character_flight_recovery *timer);

/* Turns the object's forward axis toward facing, updates the bank angle and always returns true.
   Vertical input adjusts the requested facing. settings_pointer points to s_biped_movement_flying.
   Near rest with negligible input, a forward dot product above threshold keeps the current heading.
   The last parameter holds the bank angle in radians, positive to the right. */
bool __fastcall character_physics_steer_flight(
	long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
	real threshold, real *turn);

/* Sets the flyer's forward and up directions. state points to an s_biped_movement_input. In normal flight forward
   keeps the direction it has on entry and the bank angle in state determines up.
   During recovery, ticks points to an s_character_flight_recovery. The flyer then turns upright from
   the axes in state, and a zero rotation ends recovery. */
void __fastcall character_physics_orient_flyer(vector3f *forward, vector3f *up, byte const *state, long *ticks);

#endif
