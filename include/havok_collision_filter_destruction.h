/* Destructor of the default collision filter. */

#ifndef HAVOK_COLLISION_FILTER_DESTRUCTION_H
#define HAVOK_COLLISION_FILTER_DESTRUCTION_H

class c_havok_collision_filter_bases;

/* Destroys the ray filter, the collection filter and the reference-counted base in that order.
   havok_default_filter_destroy calls this and frees the memory if bit 0 of its flags is set. */
void __fastcall havok_collision_filter_destroy_bases(c_havok_collision_filter_bases *filter);

#endif
