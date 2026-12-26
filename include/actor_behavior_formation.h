/* Three to ten actors gather around a leader and advance together in a line or wedge. */

#ifndef ACTOR_BEHAVIOR_FORMATION_H
#define ACTOR_BEHAVIOR_FORMATION_H

union vector2f;
struct s_slot_handler_2x;

/* Default heading when the route or the forward vector has no horizontal component. */
extern vector2f *g_real_math_unit_i2d;
extern s_slot_handler_2x g_actor_behavior_formation;

#endif
