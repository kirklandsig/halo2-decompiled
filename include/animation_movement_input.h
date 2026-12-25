/* The blend between a biped's fast (primary) and slow (secondary) movement animation when it is chosen by
   how far the movement control is pushed. */

#ifndef ANIMATION_MOVEMENT_INPUT_H
#define ANIMATION_MOVEMENT_INPUT_H

struct s_animation_state;
union vector3f;

/* Control strength, capped at 1, scales the primary animation's speed for animation_blend_by_speed. */
bool __stdcall animation_blend_by_input(s_animation_state *state, long object_index, vector3f const *control);

#endif
