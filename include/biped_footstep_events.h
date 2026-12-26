/* Plays the footstep effects of a biped at the frames that its animation marks. */

#ifndef BIPED_FOOTSTEP_EVENTS_H
#define BIPED_FOOTSTEP_EVENTS_H

struct s_animation_frame_event;

/* Events 2 and 3 use the two foot markers. Speed and the animation blend can override a sprint with a slow step.
   Events 9 and 10 share the movement contact point. Does nothing without animation state. */
void __stdcall biped_on_footstep_event(long biped_index, s_animation_frame_event const *event);

#endif
