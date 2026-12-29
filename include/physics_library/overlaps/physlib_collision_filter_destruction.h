/* Destructor of the default collision filter. */

#ifndef PHYSLIB_COLLISION_FILTER_DESTRUCTION_H
#define PHYSLIB_COLLISION_FILTER_DESTRUCTION_H

class c_physlib_collision_filter_bases;

/* Destroys the ray and collection filter interfaces, then the reference-counted base.
   physlib_default_filter_destroy calls this and frees the memory if bit 0 of its flags is set. */
void __fastcall physlib_collision_filter_destroy_bases(c_physlib_collision_filter_bases *filter);

#endif
