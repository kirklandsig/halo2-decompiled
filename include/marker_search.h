/* Multiplayer games use scenario markers to locate objectives and pair teleporter entrances
   with exits. A search can filter the markers by three keys and by distance from a point. */

#ifndef MARKER_SEARCH_H
#define MARKER_SEARCH_H

/* A key of -1 matches any value. A NULL point disables both distance tests.
   The return value is the number of marker indices written to results. */
long marker_find_matching(point3f const *point, real height, short key_a, short key_b, short key_c, long maximum_count, long *results, real radius);
point3f *object_get_world_position(long object_index, point3f *result);

#endif
