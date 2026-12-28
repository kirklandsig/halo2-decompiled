/* Blends a biped's fast and slow movement animations by how far its movement control is pushed. The control comes
   from a player or from an actor, a character that the game moves. */

#ifndef ANIMATION_MOVEMENT_INPUT_H
#define ANIMATION_MOVEMENT_INPUT_H

struct s_animation_state;
union vector3f;

/* Blends the fast and slow movement clips by how far the control is pushed.
   Multiplies the fast clip's average movement per frame by ticks per second and the approximate
   length of control, capped at one. Passes this velocity to animation_blend_by_speed.
   Returns true if animation_blend_by_speed sets the slow clip's weight and the fast clip's
   playback rate. The slow clip's weight can still be zero.
   Zero input or failure clears the slow clip's weight and returns false.
   awake_ticks is a short countdown after the object is created. While it is positive or a
   transition awaits an event, leaves the blend unchanged and returns false.
   An object_index of NONE skips the awake test. */
bool __stdcall animation_blend_by_input(s_animation_state *state, long object_index, vector3f const *control);

#endif
