/* How a flock member chooses its speed and heading and knows when it has reached its destination. */

#ifndef FLOCK_STEERING_H
#define FLOCK_STEERING_H

/* Writes the creature's movement request: the heading and speed it wants for this tick.
   Skips attached creatures and those without a flock controller. Adds wander, boundary steering and
   threat avoidance to the heading, then steers with neighbors and toward the destination. Can move a
   stray member back inside the flock volume. A positive distance inside the arrival radius marks the
   member for deletion. A nonpositive radius defaults to one world unit. */
void __fastcall flock_member_update_steering(long flock_index, long member_object_index);

#endif
