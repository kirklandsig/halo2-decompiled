/* A paired collision shape uses one child for bounds and another for ray tests. */

#ifndef HAVOK_PAIRED_SHAPE_EXPORT_H
#define HAVOK_PAIRED_SHAPE_EXPORT_H

class c_havok_paired_shape_source;
struct s_havok_paired_shape_description;

/* Copy the user value and both child pointers without taking references. */
void __cdecl havok_paired_shape_get_description(
	c_havok_paired_shape_source const *object, s_havok_paired_shape_description *out);

#endif
