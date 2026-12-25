/* A placed shape exchanges its object settings, rotation and translation with a description. */

#ifndef HAVOK_PLACED_SHAPE_SETTINGS_H
#define HAVOK_PLACED_SHAPE_SETTINGS_H

class c_havok_placed_query_shape;
struct s_havok_placed_shape_description;

void __cdecl havok_placed_shape_get_description(
	c_havok_placed_query_shape const *object, s_havok_placed_shape_description *description);

/* The pose changes only when the new transform differs by more than the tolerance. */
void __cdecl havok_placed_shape_apply_description(
	c_havok_placed_query_shape *object, s_havok_placed_shape_description const *description);

#endif
