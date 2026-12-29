/* Destroying the base classes of the mask collision filter. */

#ifndef HAVOK_COLLISION_CLEANUP_H
#define HAVOK_COLLISION_CLEANUP_H

class c_havok_collision_filter_base;

/* Destroys the ray and collection filter interfaces, then the reference-counted base.
   The caller owns the storage. */
void __fastcall havok_filter_destroy_bases(c_havok_collision_filter_base *filter);

#endif
