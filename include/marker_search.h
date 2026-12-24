/* MARKER_SEARCH.H: lookups in the marker table of g_scenario */

#ifndef MARKER_SEARCH_H
#define MARKER_SEARCH_H

long marker_find_matching(point3f const *point, real height, short key_a, short key_b, short key_c, long maximum_count, long *results, real radius);
point3f *object_get_world_position(long object_index, point3f *result);

#endif
