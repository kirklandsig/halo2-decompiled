/* The physics of walking characters, bipeds and creatures alike: which contacts carry a character, how it
   moves along with a platform or another body it stands on, and its velocity, upright direction and
   ground surface in each tick. */

#ifndef CHARACTER_PHYSICS_WALKING_H
#define CHARACTER_PHYSICS_WALKING_H

#include "base_definitions.h"

struct s_shape_state;
struct s_shape_side;
struct s_shape_contact;
union vector3f;
struct s_shape_carrier_contact;
struct transform4x3f;

extern transform4x3f *g_real_math_identity_matrix4x3;

/* Clears support and movement history and restores the default ground normal, material and transform. */
void __fastcall character_physics_reset_walker(s_shape_state *state);

/* Selects the larger horizontal control axis, preferring forward or back on a tie.
   With all three controls zero the previous direction stands. */
void __fastcall character_physics_select_step_direction(s_shape_side *side, s_shape_contact const *contact);

/* Keeps the character upright or turns its up vector toward the ground normal at up to
   300 degrees per second if it follows surfaces. Projects forward onto the plane perpendicular to up. */
void __fastcall character_physics_orient_walker(
	s_shape_state const *ground, vector3f *up_result, vector3f *forward_result,
	s_shape_carrier_contact const *state);

void __fastcall vector3f_cross_product(vector3f const *first, vector3f const *second, vector3f *product);

/* Writes an s_biped_physics_move at out. Computes the step relative to the support and adds
   its velocity back. A tracked body can turn the character's axes. A sampled platform supplies
   no rotation. Conveyor motion replaces the support velocity and skips the turn. */
void __stdcall character_physics_step_walker(
	s_shape_state *history, byte *out, s_shape_carrier_contact const *contact);

/* Reads an s_biped_physics_input at request and writes an s_biped_physics_result at out.
   Updates the ground normal, material and landing speed. A jump or its contact delay skips
   the ground search and clears the surface. An inactive component always counts as grounded. */
void __fastcall character_physics_update_ground_contact(byte const *request, s_shape_state *history, byte *out);

#endif
