/* A placed shape exchanges its object settings, rotation and translation with a description. */

#ifndef HAVOK_PLACED_SHAPE_SETTINGS_H
#define HAVOK_PLACED_SHAPE_SETTINGS_H

class c_havok_placed_query_volume;
struct s_havok_placed_shape_description;

/* Exports the placed shape's properties, filter, collision shape, broad phase type and pose.
   The broad phase is the first search for objects whose bounds overlap.
   The caller must supply an empty property list because export appends the properties. */
void __cdecl havok_placed_shape_get_description(
	c_havok_placed_query_volume const *object, s_havok_placed_shape_description *description);

/* Replaces the filter and properties, keeping the shape and broad phase type.
   If an x, y or z component of a rotation column or the translation differs by more than 0.0001,
   the shape must be in a world to update its pose and overlaps. */
void __cdecl havok_placed_shape_apply_description(
	c_havok_placed_query_volume *object, s_havok_placed_shape_description const *description);

#endif
