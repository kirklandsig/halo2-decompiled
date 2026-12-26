/* How a flock member chooses its speed and heading and knows when it has reached its destination. */

#ifndef FLOCK_STEERING_H
#define FLOCK_STEERING_H

/* Skips attached creatures and nonmembers. Adds wander, boundary and threat avoidance to the
   heading, then steers with neighbors and toward the destination. A positive distance inside
   the arrival radius marks the member for deletion. Writes the creature's movement request. */
void __fastcall flock_member_update_steering(long flock_index, long member_object_index);

#endif
