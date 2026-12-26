/* Script object lists share a pool of links to objects. A separate helper fits a sphere around points. */

#ifndef OBJECT_LIST_STORAGE_H
#define OBJECT_LIST_STORAGE_H

#include "base_definitions.h"

union point3f;

/* Counts entries whose objects have not depleted their body vitality. A list index of NONE gives zero. */
short __fastcall object_list_get_survivor_count(long list_index);

/* Allocates the pools for 48 script object lists and the 128 references they share. */
void __fastcall object_list_allocate_pools(void);

/* Removes the first reference to an object, decreases the list count and reports whether it was found. */
bool __fastcall object_list_erase_reference(long list_index, long object_index);

/* Frees every list that no script variable holds, with its references. */
void __fastcall object_lists_garbage_collect(void);

/* Centers a sphere between the two points farthest apart and makes its radius reach all the points. The
   result holds them all but is not always the smallest such sphere. With no points the center is
   the origin and the radius is zero. With one point the center is that point and the radius is zero. */
void __fastcall bounding_sphere_from_points(point3f const *points, long count, point3f *center, real *radius);

#endif
