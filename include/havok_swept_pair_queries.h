/* Havok registers collision queries for a swept shape against a convex shape or another swept shape. */

#ifndef HAVOK_SWEPT_PAIR_QUERIES_H
#define HAVOK_SWEPT_PAIR_QUERIES_H

struct s_havok_collision_dispatcher;

/* Installs both pair orders and extends the convex pair test to recognize the swept agent. */
void __cdecl havok_swept_pair_register(s_havok_collision_dispatcher *table);

#endif
