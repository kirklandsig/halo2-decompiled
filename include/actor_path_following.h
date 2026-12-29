/* Extend a movement pause, express a movement vector relative to a new facing or update idle animations.
   See actor_path_movement.h for the functions that follow the route. */

#ifndef ACTOR_PATH_FOLLOWING_H
#define ACTOR_PATH_FOLLOWING_H

union vector3f;

/* Raise the remaining pause to at least ticks. Always returns true. */
bool __fastcall actor_extend_movement_pause(long actor_index, short ticks);

/* Converts a movement vector from the frame of the controlled object to that of the given forward
   direction. Both frames use world up as a reference to find the left axis. */
void __stdcall actor_transform_movement_input(long object_index, vector3f const *forward, vector3f *vector);

/* Schedule random idles on foot, even while moving if allowed. In a vehicle the timer still
   restarts without requesting an idle. Return to the base idle when a script, alertness
   or another action interrupts one. */
void __fastcall actor_update_idle_animation(long actor_index);

#endif
