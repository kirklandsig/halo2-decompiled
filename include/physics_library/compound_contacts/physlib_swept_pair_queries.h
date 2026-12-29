/* The physics library registers collision queries for a swept shape against a convex shape or another swept shape. */

#ifndef PHYSLIB_SWEPT_PAIR_QUERIES_H
#define PHYSLIB_SWEPT_PAIR_QUERIES_H

struct s_physlib_collision_dispatcher;

/* Installs the swept agent factory for both pair orders and for two swept shapes.
   Penetration, closest-point and linear cast queries keep the ordinary convex handlers.
   The convex pair test also recognizes the swept agent. */
void __cdecl physlib_swept_pair_register(s_physlib_collision_dispatcher *table);

#endif
