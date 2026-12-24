// @flags /O2 /arch:SSE /Gr
/* COLLISION_OBJECT_CONTAINMENT.CPP: tests a point against each shape of a lookup (built
   with SSE, apart from its neighbours in havok_bsp_surface_keys.cpp) */

#include "base_definitions.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"

struct s_table;
struct s_iterator
{
	s_table *table;
	signed char bytes[16];
	union
	{
		dword position;
		struct
		{
			byte first;
			byte item;
			byte sub;
			byte group;
		};
	};
	void *current;

	bool advance();
};

struct s_mix_output;
struct s_mix_source;
struct s_bsp3d;
void collision_model_bsp_iterator_initialize(dword id, s_mix_output *output, s_mix_source *source, signed char *indices);
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

// Transforms the point into each selected node frame and returns true if any BSP places it in solid space.
// @retail 0x1efdc0
bool collision_model_is_point_inside(s_lookup *lookup, const point3f *point)
{
	s_lookup *const *lookup_reference = &lookup;
	s_iterator iterator;
	collision_model_bsp_iterator_initialize((dword)(*lookup_reference)->tag_b, (s_mix_output *)&iterator,
		(s_mix_source *)(*lookup_reference)->tag_a, (signed char *)(*lookup_reference)->pointer_a);
	while (iterator.advance())
	{
		const transform4x3f *matrix = (const transform4x3f *)(*lookup_reference)->pointer_b + (iterator.position & 0xff);
		point3f local;
		if (matrix->scale != 0.0f)
		{
			real x = point->x - matrix->position.x;
			real y = point->y - matrix->position.y;
			real z = point->z - matrix->position.z;
			if (matrix->scale != 1.0f)
			{
				real inverse = 1.0f / matrix->scale;
				x *= inverse;
				y *= inverse;
				z *= inverse;
			}
			local.x = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
			local.y = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
			local.z = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
		}
		else
		{
			local.x = 0.0f;
			local.y = 0.0f;
			local.z = 0.0f;
		}
		if (bsp3d_find_leaf((s_bsp3d *)iterator.current, 0, &local) == NONE)
			return true;
	}
	return false;
}
