/* How a creature gathers, attacks, holds back, takes a body, scatters or follows a script. */

#ifndef SWARM_CREATURE_STEERING_H
#define SWARM_CREATURE_STEERING_H

union vector3f;

extern vector3f *g_real_math_backward3d;

/* Sets facing, throttle and leaps. Attachment takes priority over a body claim, which takes priority over
   the actor's order. Leaves creatures without swarm control or character swarm settings alone. */
void __stdcall swarm_creature_update_steering(long actor_index, long object_index);

#endif
