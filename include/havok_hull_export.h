/* The physics type system saves a convex hull as a list of vertices and a list of planes. */

#ifndef HAVOK_HULL_EXPORT_H
#define HAVOK_HULL_EXPORT_H

#include <xmmintrin.h>

struct s_havok_hull_export_block;
struct s_havok_convex_hull_description;

class c_havok_hull_description_source
{
public:
	char unknown0[0x30];
	s_havok_hull_export_block *blocks;
	char unknown34[0xd0 - 0x34];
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
