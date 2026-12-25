/* Plays the footstep effects of a biped at the frames that its animation marks. */

#ifndef BIPED_FOOTSTEP_EVENTS_H
#define BIPED_FOOTSTEP_EVENTS_H

struct s_animation_frame_event;

/* For the biped indexed by arg_159e6d_4, events 2 and 3 select foot markers 0 and 1. */
void __stdcall biped_on_footstep_event(long arg_159e6d_4, s_animation_frame_event const *event);

#endif
