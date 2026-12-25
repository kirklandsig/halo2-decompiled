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

void __fastcall character_physics_reset_walker(s_shape_state *state);

/* Chooses the direction for the movement animation from the larger horizontal component of the controls: 2
   right, 3 left, 4 forward or 5 back. Without any input the direction stays as it was. */
void __fastcall character_physics_select_step_direction(s_shape_side *side, s_shape_contact const *contact);

/* Keeps the character upright, or turns it gradually toward the ground's normal if it can follow surfaces,
   and makes its forward vector fit. */
void __fastcall character_physics_orient_walker(
	s_shape_state const *ground, vector3f *up_result, vector3f *forward_result,
	s_shape_carrier_contact const *state);

void __fastcall vector3f_cross_product(vector3f const *a, vector3f const *b, vector3f *out);

/* Computes velocity relative to the platform or support body, restores its velocity and rotates the
   character's forward and up vectors with it. */
void __stdcall character_physics_step_walker(
	s_shape_state *history, byte *out, s_shape_carrier_contact const *contact);

/* Updates the ground normal and material after physics. */
void __fastcall character_physics_update_ground_contact(byte const *request, s_shape_state *history, byte *out);

extern transform4x3f *g_real_math_identity_matrix4x3;

#endif
