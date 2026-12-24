// @flags /O2 /arch:SSE /Gr
/* Tests a line against the collision model of an object, in the pose and with the permutations that the
   object has at the moment. */

#include <string.h>
#include <float.h>
#include "base_definitions.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"
#include "havok_bsp_rigid_body.h"

struct s_table;
/* For each region, bytes selects the permutation whose BSPs the iterator visits. position packs four
   indices for the current BSP, from low byte to high byte. They identify its node (first), its place in
   the permutation (item), the permutation (sub) and the region (group). */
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
void collision_model_bsp_iterator_initialize(dword id, s_mix_output *output, s_mix_source *source, signed char *indices);

struct s_bsp_collision_tree;
struct s_bsp_trace_result
{
 real fraction;
 plane3f const *field_4;
 long field_8;
 long field_c;
 long field_10;
 byte field_14;
 byte field_15;
 short field_16;
 long leaf_count;
 long field_1c[256];
};

struct s_bsp_trace_context
{
 dword flags;
 s_bsp_collision_tree const *geometry;
 short breakable_surface_count;
 dword const *breakable_surface_mask;
 point3f const *origin;
 vector3f const *direction;
 s_bsp_trace_result *hit_output;
 long previous_leaf_index;
 byte previous_leaf_state;
 long crossing_plane_index;
};

/* position packs the hit BSP's indices. Here item holds the region, which the iterator calls group. */
struct s_lookup_ray_result
{
 dword position;
 short node;
 short item;
 s_bsp_trace_result hit;
};

void matrix4x3_invert(const transform4x3f *matrix, transform4x3f *inverse);
bool __stdcall collision_bsp_trace_node(s_bsp_trace_context *query, long root, real start, real end);

/* Transforms a point by the matrix. The x coordinate is summed term by term to match the original's code. */
static inline void transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *result)
{
 real x = point->x, y = point->y, z = point->z;
 if (matrix->scale != 1.0f)
 {
  x = matrix->scale * x;
  y = matrix->scale * y;
  z = matrix->scale * z;
 }
 real term_a = matrix->up.i * z;
 real term_b = matrix->forward.i * x;
 real term_c = matrix->left.i * y;
 result->x = term_a + term_b + term_c + matrix->position.x;
 result->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
 result->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

/* The segment offset takes the same scale and rotation as its start point, without translation. */
static inline void transform4x3f_apply_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *result)
{
 real i = vector->i, j = vector->j, k = vector->k;
 if (matrix->scale != 1.0f)
 {
  i *= matrix->scale;
  j *= matrix->scale;
  k *= matrix->scale;
 }
 result->i = matrix->up.i * k + matrix->left.i * j + matrix->forward.i * i;
 result->j = matrix->up.j * k + matrix->left.j * j + matrix->forward.j * i;
 result->k = matrix->up.k * k + matrix->left.k * j + matrix->forward.k * i;
}

// Finds the nearest hit along the full offset direction, leaving the fraction at FLT_MAX on a miss.
// Bit 4 of the flags from collision_flags_to_test_flags skips breakable surfaces. Otherwise they count
// as intact. The leaf list describes the last BSP tested, even if an earlier BSP supplied the hit.
// @retail 0x1eff40
bool collision_model_trace_segment(s_lookup *lookup, long flags, const point3f *point,
 const vector3f *direction, s_lookup_ray_result *result)
{
 s_bsp_trace_result *hit = &result->hit;
 bool found = false;
 s_iterator iterator;
 hit->fraction = FLT_MAX;
 collision_model_bsp_iterator_initialize((dword)lookup->tag_b, (s_mix_output *)&iterator,
  (s_mix_source *)lookup->tag_a, (signed char *)lookup->region_permutations);
 while (iterator.advance())
 {
  dword position = iterator.position;
  long node = iterator.position & 0xff;
  transform4x3f inverse;
  matrix4x3_invert((const transform4x3f *)lookup->matrices_by_node + node, &inverse);
  point3f local_point;
  transform4x3f_apply_point(&inverse, point, &local_point);
  vector3f local_direction;
  transform4x3f_apply_vector(&inverse, direction, &local_direction);
  s_bsp_trace_context query;
  query.flags = flags;
  query.geometry = (s_bsp_collision_tree const *)iterator.current;
  query.breakable_surface_count = 0;
  query.breakable_surface_mask = NULL;
  query.origin = &local_point;
  query.direction = &local_direction;
  query.hit_output = hit;
  real fraction = hit->fraction;
  hit->fraction = fraction < 0.0f ? 0.0f : fraction;
  hit->leaf_count = 0;
  query.previous_leaf_index = NONE;
  query.previous_leaf_state = 0;
  query.crossing_plane_index = NONE;
  if (collision_bsp_trace_node(&query, 0, 0.0f, fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction))
  {
   result->position = position;
   result->node = (short)node;
   result->item = iterator.group;
   found = true;
  }
 }
 return found;
}
