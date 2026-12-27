/* Blend a biped's fast and slow movement animations according to how far the player pushes the control. */

#ifndef ANIMATION_MOVEMENT_INPUT_H
#define ANIMATION_MOVEMENT_INPUT_H

struct s_animation_state;
union vector3f;

/* Returns true if animation_blend_by_speed sets the slow clip's weight and the fast clip's
   playback rate from the control strength. The slow clip's weight can still be zero.
   Multiplies the fast clip's average movement per frame by ticks per second and the approximate
   length of control, capped at one. Passes this velocity to animation_blend_by_speed.
   Zero input or failure clears the slow clip's weight and returns false.
   While awake_ticks is positive or a transition awaits an event, leaves the blend unchanged and
   returns false. An object_index of NONE skips the awake test. */
bool __stdcall animation_blend_by_input(s_animation_state *state, long object_index, vector3f const *control);

#endif
