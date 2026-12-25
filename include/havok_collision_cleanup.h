/* Freeing shapes and the broad phase's sweep, taking down collision filters, and dropping the shape and
   the body of the level. */

#ifndef HAVOK_COLLISION_CLEANUP_H
#define HAVOK_COLLISION_CLEANUP_H

class c_havok_collision_filter_base;
class c_havok_reference_counted;

/* Destroys the bases of a filter, the last one first. */
void __fastcall havok_filter_destroy_bases(c_havok_collision_filter_base *filter);

extern c_havok_reference_counted *g_havok_bsp_surface_shape;

#endif
