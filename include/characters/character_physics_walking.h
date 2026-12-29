/* The physics of walking characters, bipeds and creatures alike: which contacts carry a character, how it
   moves along with a platform or another body it stands on, and its velocity, upright direction and
   ground surface in each tick. Two general math helpers are declared here too: the identity transform and a
   cross product whose output can be one of its inputs. */

#ifndef CHARACTER_PHYSICS_WALKING_H
#define CHARACTER_PHYSICS_WALKING_H

#include "base_definitions.h"

struct s_walker_state; /* what a walker remembers between ticks, in character_physics_records.h */
union vector3f;
struct s_biped_movement_input;
struct s_biped_physics_move;
struct transform4x3f;

/* The transform that changes nothing. A walker without a support starts from it. */
extern transform4x3f *g_real_math_identity_matrix4x3;

/* Clears support and movement history and restores the default ground normal, material and transform. */
void __fastcall character_physics_reset_walker(s_walker_state *walker_state);

/* Chooses the direction of the movement animation from the larger horizontal control axis, preferring forward or
   back on a tie. With all three controls zero the previous direction stands. */
void __fastcall character_physics_select_step_direction(
	s_biped_physics_move *move, s_biped_movement_input const *input);

/* Keeps the character upright or turns its up vector toward the ground normal if it follows surfaces.
   The turn is limited to 300 degrees per second unless the two vectors are opposite.
   In that case the character takes the ground normal immediately.
   Projects forward onto the plane perpendicular to up. */
void __fastcall character_physics_orient_walker(
	s_walker_state const *walker_state, vector3f *up_result, vector3f *forward_result,
	s_biped_movement_input const *input);

/* Writes the cross product of first and second to product, which can be one of them. */
void __fastcall vector3f_cross_product(vector3f const *first, vector3f const *second, vector3f *product);

/* Computes the walker's motion for this tick in the s_biped_physics_move at out. The caller must have set its forward
   and up vectors and cleared its flags and ground velocity.
   The step is relative to the support, whose velocity is added back. The settled carrier is the last carrier
   confirmed by ground contact. It comes first if its velocity can be sampled (a sampled platform).
   Otherwise the walker looks for a supporting body through the contacts (a tracked body).
   It can find no usable support motion.
   A tracked body can turn the character's axes. A sampled platform supplies no rotation.
   Conveyor motion replaces the support velocity and skips the turn. */
void __stdcall character_physics_step_walker(
	s_walker_state *walker_state, byte *out, s_biped_movement_input const *input);

/* Updates the walker's ground normal, material and landing speed in walker_state. Reports contact flags and indices
   in the s_biped_physics_result at out. The request points to an s_biped_physics_input.
   The caller must set the result's three indices to NONE and clear any previous k_contact_landed flag.
   This function clears k_contact_airborne and no other flag. It sets k_contact_airborne again if it finds no
   walkable ground, on a jump or during the brief delay after a jump. It can set k_contact_landed on a new landing.
   The jump and the delay both skip the ground search and clear the surface. An inactive component always
   counts as grounded. */
void __fastcall character_physics_update_ground_contact(
	byte const *request, s_walker_state *walker_state, byte *out);

#endif
