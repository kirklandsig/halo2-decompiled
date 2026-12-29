/* Destroying a hull description releases only the vertex and plane arrays it owns. */

#ifndef HAVOK_HULL_DESCRIPTION_CLEANUP_H
#define HAVOK_HULL_DESCRIPTION_CLEANUP_H

/* This view of s_havok_convex_hull_description gives each array a destructor that frees its owned storage. */
class c_havok_hull_description_storage;

/* This callback destroys the description in place. The caller retains the memory that holds it. */
void __cdecl havok_hull_type_release_description(c_havok_hull_description_storage *object);

#endif
