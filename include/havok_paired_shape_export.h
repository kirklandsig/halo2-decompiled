#ifndef HAVOK_PAIRED_SHAPE_EXPORT_H
#define HAVOK_PAIRED_SHAPE_EXPORT_H

class c_havok_paired_shape_source;
struct s_havok_paired_shape_description;

/* A paired shape stores a user value and separate references for bounds and ray tests. */
void __cdecl havok_paired_shape_get_description(
	c_havok_paired_shape_source const *object, s_havok_paired_shape_description *out);

#endif
