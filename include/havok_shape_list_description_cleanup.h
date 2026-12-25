/* A shape list description releases the storage it owns for child pointers and collision filters. */

#ifndef HAVOK_SHAPE_LIST_DESCRIPTION_CLEANUP_H
#define HAVOK_SHAPE_LIST_DESCRIPTION_CLEANUP_H

class c_havok_list_description_storage;

/* The cleanup callback destroys the description in place and leaves its memory to the caller. */
void __cdecl havok_shape_list_release_description(c_havok_list_description_storage *object);

#endif
