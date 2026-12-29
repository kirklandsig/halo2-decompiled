/* A placed shape is a query volume that holds a collision shape and the transform that places it.
   These functions copy the filter, properties and pose to or from a description. */

#ifndef PHYSLIB_PLACED_SHAPE_SETTINGS_H
#define PHYSLIB_PLACED_SHAPE_SETTINGS_H

class c_physlib_placed_query_volume;
struct s_physlib_placed_shape_description;

/* Exports the placed shape's properties, filter, collision shape, broad phase type and pose.
   The broad phase is the first search for objects whose bounds overlap.
   The caller must supply an empty property list because export appends the properties. */
void __cdecl physlib_placed_shape_get_description(
	c_physlib_placed_query_volume const *object, s_physlib_placed_shape_description *description);

/* Applies the description's filter, properties and pose, keeping the shape and broad phase type.
   The pose changes only if an x, y or z component of a rotation column or the translation differs by more
   than 0.0001. The volume must then belong to a world to update its bounds and overlaps. */
void __cdecl physlib_placed_shape_apply_description(
	c_physlib_placed_query_volume *object, s_physlib_placed_shape_description const *description);

#endif
