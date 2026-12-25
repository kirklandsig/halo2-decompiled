/* The steering of one member of a flock: the forces that act on it, added up in order of importance, and
   the speed and heading that come of them. */

#ifndef FLOCK_STEERING_H
#define FLOCK_STEERING_H

/* Starts with the current heading and adds wander, boundary steering and threat avoidance. */
void __fastcall flock_member_update_steering(long flock_index, long member_object_index);

#endif
