/* How an actor follows its path: aiming at the current point, going on to the next one and noticing that
   it has arrived. */

#ifndef ACTOR_PATH_FOLLOWING_H
#define ACTOR_PATH_FOLLOWING_H

union vector3f;

/* Keeps the actor from moving for at least the requested number of ticks. */
bool __fastcall actor_extend_movement_pause(long actor_index, short value);

/* Converts a movement vector from the frame of the controlled object to that of the given forward
   direction. Both frames use world up as a reference to find the left axis. */
void __stdcall actor_transform_movement_input(long object_index, vector3f const *forward, vector3f *vector);

void __fastcall actor_update_idle_animation(long actor_index);

#endif
