/* Destroying a hull description releases its vertex and plane arrays. */

#ifndef HAVOK_HULL_DESCRIPTION_CLEANUP_H
#define HAVOK_HULL_DESCRIPTION_CLEANUP_H

class c_havok_hull_description_storage;

/* This callback destroys the description in place. The caller retains the memory that holds it. */
void __cdecl havok_hull_type_release_description(c_havok_hull_description_storage *object);

#endif
