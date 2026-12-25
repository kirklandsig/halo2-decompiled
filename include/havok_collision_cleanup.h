/* Freeing shapes and the broad phase sweep and taking down collision filters. */

#ifndef HAVOK_COLLISION_CLEANUP_H
#define HAVOK_COLLISION_CLEANUP_H

class c_havok_collision_filter_base;
/* Destroys the bases of a filter, the last one first. */
void __fastcall havok_filter_destroy_bases(c_havok_collision_filter_base *filter);

#endif
