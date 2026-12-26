/* Blend a biped's fast and slow movement animations according to how far the player pushes the control. */

#ifndef ANIMATION_MOVEMENT_INPUT_H
#define ANIMATION_MOVEMENT_INPUT_H

struct s_animation_state;
union vector3f;

/* Scale the primary clip's speed by control strength capped at one. Return true if the speed blend
   succeeds. Zero input or failure clears the slow clip's weight. While awake_ticks is positive
   or a transition awaits an event, leave the blend unchanged and return false. */
bool __stdcall animation_blend_by_input(s_animation_state *state, long object_index, vector3f const *control);

#endif
