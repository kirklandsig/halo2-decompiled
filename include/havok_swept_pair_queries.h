/* The swept pair agent extends a swept shape along its motion only when the body's speed exceeds the
   threshold and havok_can_apply_shape_velocity allows it. */

#ifndef HAVOK_SWEPT_PAIR_QUERIES_H
#define HAVOK_SWEPT_PAIR_QUERIES_H

struct s_havok_collision_dispatcher;

/* Shape kind 23 can sweep against kind 1 in either order or against another swept shape. */
void __cdecl havok_swept_pair_register(s_havok_collision_dispatcher *table);

#endif
