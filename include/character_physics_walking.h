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

/* Keeps the character upright, or turns it gradually toward the ground's normal if it can follow surfaces,
   and makes its forward vector fit. */
void __fastcall character_physics_orient_walker(
	s_shape_state const *ground, vector3f *up_result, vector3f *forward_result,
	s_shape_carrier_contact const *state);

void __fastcall vector3f_cross_product(vector3f const *first, vector3f const *second, vector3f *product);

/* Computes velocity relative to the platform or support body, restores its velocity and rotates the
   character's forward and up vectors with it. */
void __stdcall character_physics_step_walker(
	s_shape_state *history, byte *out, s_shape_carrier_contact const *contact);

/* Updates the ground normal, material and landing speed. Writes contact and landing flags to
   the physics result. An inactive body always counts as grounded. */
void __fastcall character_physics_update_ground_contact(byte const *request, s_shape_state *history, byte *out);

#endif
