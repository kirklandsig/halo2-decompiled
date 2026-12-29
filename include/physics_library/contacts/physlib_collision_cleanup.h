/* Destroying the base classes of the mask collision filter. */

#ifndef PHYSLIB_COLLISION_CLEANUP_H
#define PHYSLIB_COLLISION_CLEANUP_H

class c_physlib_collision_filter_base;

/* Destroys the ray and collection filter interfaces, then the reference-counted base.
   The caller owns the storage. */
void __fastcall physlib_filter_destroy_bases(c_physlib_collision_filter_base *filter);

#endif
