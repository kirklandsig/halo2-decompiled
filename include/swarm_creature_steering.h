/* The steering of one creature of a swarm: how it gathers, attacks, keeps its distance, takes a body,
   scatters or follows a command script. */

#ifndef SWARM_CREATURE_STEERING_H
#define SWARM_CREATURE_STEERING_H

union vector3f;

/* Turns the order of the swarm's actor into the facing, the movement and the leaps of one creature. A
   creature that has a parent gets order 4 instead, and one that is sent to a body order 5. */
void __stdcall swarm_creature_update_steering(long actor_index, long object_index);

extern vector3f *g_real_math_backward3d;

#endif
