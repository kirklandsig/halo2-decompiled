/* The physics type system saves a convex hull as a list of vertices and a list of planes. */

#ifndef HAVOK_HULL_EXPORT_H
#define HAVOK_HULL_EXPORT_H

#include <xmmintrin.h>

struct s_havok_hull_export_block;
struct s_havok_convex_hull_description;

/* This view of c_shape_arrays in allocated_hull_shape.h reads the hull's vertices and planes. */
class c_havok_hull_description_source
{
public:
	char shape_fields[0x10]; /* End with the user value and the radius, which c_havok_shape_export_view copies. */
	char bounding_box[0x20]; /* Half extents and center. */
	s_havok_hull_export_block *blocks;
	char block_storage[0xd0 - 0x34]; /* The number of blocks, the capacity and room for three blocks. */
	int vertex_count;
	__m128 *planes;
	int plane_count;

	void havok_hull_export_description(s_havok_convex_hull_description *out) const;
};

/* Copy the user value, radius and planes into an initialized description, reusing its arrays when they fit.
   Unpack one vector per vertex, setting its fourth component to zero and skipping unused lanes in the last block. */
void __cdecl havok_hull_type_get_description(
	c_havok_hull_description_source const *object, s_havok_convex_hull_description *out);

#endif
