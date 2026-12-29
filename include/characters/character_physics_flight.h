/* How a flying character moves, chooses a movement animation, turns and banks, and rights itself after a fall. */

#ifndef CHARACTER_PHYSICS_FLIGHT_H
#define CHARACTER_PHYSICS_FLIGHT_H

#include "real_math_types.h"

struct s_biped_physics_move;
struct s_biped_movement_input;
struct s_character_flight_recovery;

/* Computes a flyer's velocity for this tick in world space and writes it to out. The body's velocity moves toward the
   requested velocity times the scale. The change is limited to acceleration times tick duration,
   except that a difference below 0.0001 units per second is taken in full. Each call also counts the
   recovery from a fall down by one tick and stops at zero. */
void __stdcall character_physics_compute_flight_velocity(
	s_character_flight_recovery *recovery, s_biped_physics_move *out, s_biped_movement_input const *input);

/* Chooses the direction of the flight animation from the stronger horizontal control and writes it to
   result->direction (e_movement_direction): right, left, forward or back, or idle if both controls are negligible. */
void __fastcall character_physics_select_flight_direction(
	s_biped_movement_input const *input, s_biped_physics_move *result);

/* Gives a flying character 1.5 seconds to right itself after a fall, starting without angular velocity. */
void __fastcall character_physics_start_flight_recovery(s_character_flight_recovery *recovery);

/* Turns the object's forward axis toward facing, updates the bank angle and always returns true.
   Vertical input adjusts the requested facing. settings_pointer points to s_biped_movement_flying.
   Near rest with negligible input, a forward dot product above threshold keeps the current heading.
   The last parameter holds the bank angle in radians, positive to the right. */
bool __fastcall character_physics_steer_flight(
	long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
	real threshold, real *bank_angle);

/* Sets the flyer's forward and up directions. In normal flight forward keeps the direction it has on entry and
   the input's bank angle determines up. While recovery has ticks left, the flyer turns upright from the input's axes
   instead, and a zero rotation ends recovery. */
void __fastcall character_physics_orient_flyer(
	vector3f *forward, vector3f *up, s_biped_movement_input const *input, s_character_flight_recovery *recovery);

#endif
