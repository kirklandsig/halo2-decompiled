/* Plays the footstep effects of a biped at the frames that its animation marks. */

#ifndef BIPED_FOOTSTEP_EVENTS_H
#define BIPED_FOOTSTEP_EVENTS_H

struct s_animation_frame_event;

/* Events 2 and 3 use the two foot markers. At speed 1.5 units per second or less, or below half
   strength after the slow stride is blended in, even a sprint uses the slow step.
   Events 9 and 10 use fixed effects at the movement contact point. Does nothing without animation state. */
void __stdcall biped_on_footstep_event(long biped_index, s_animation_frame_event const *event);

#endif
