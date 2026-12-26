/* Destructor of the default collision filter. */

#ifndef HAVOK_COLLISION_FILTER_DESTRUCTION_H
#define HAVOK_COLLISION_FILTER_DESTRUCTION_H

class c_havok_collision_filter_bases;

/* Destroys the bases of the filter, the last one first. The filter itself has nothing to clean up.
   havok_default_filter_destroy calls this and frees the memory if bit 0 of its flags is set. */
void __fastcall havok_collision_filter_destroy_bases(c_havok_collision_filter_bases *filter);

#endif
