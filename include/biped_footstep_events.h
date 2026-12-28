/* Plays the footstep effects of a biped at the frames that its animation marks. */

#ifndef BIPED_FOOTSTEP_EVENTS_H
#define BIPED_FOOTSTEP_EVENTS_H

struct s_animation_frame_event;

/* Requests the effect of an animation event that marks a step. The two foot events select the first
   and second foot contact points. A step at 1.5 units per second or less, or below half strength after
   the slow stride is blended in, uses the slow effect. The pivot event (_animation_event_pivot) and
   event 10 (_animation_event_other_step_10) use fixed effects at the movement contact point.
   Every event, even one without an effect, saves its strength in footstep_scale for the sound of a later
   pivot (biped_play_pivot_effect). Does nothing without animation state. */
void __stdcall biped_on_footstep_event(long biped_index, s_animation_frame_event const *event);

#endif
