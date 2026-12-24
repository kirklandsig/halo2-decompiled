// @flags /O2 /arch:SSE /Gr
/* COLLISION_MODEL_SEGMENT_TRACE.CPP: casts a ray against each shape of a lookup (built with
   SSE, apart from its neighbours in havok_bsp_surface_keys.cpp) */

#include <string.h>
#include <float.h>
#include "base_definitions.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"
#include "havok_bsp_rigid_body.h"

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

struct s_lookup_ray_result
{
 dword position;
 short node;
 short item;
 s_bsp_trace_result hit;
};

void matrix4x3_invert(const transform4x3f *matrix, transform4x3f *inverse);
bool __stdcall collision_bsp_trace_node(s_bsp_trace_context *query, long root, real start, real end);

/* the point and the vector in the matrix's frame; the point's x row is
   summed term by term, as trigger_volumes.cpp's transform4x3f_apply_point
   does, which keeps retail's order of the products */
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

// Traces a segment through each active collision BSP and saves the closest hit with its node and region.
// @retail 0x1eff40
bool collision_model_trace_segment(s_lookup *lookup, long flags, const point3f *point,
 const vector3f *direction, s_lookup_ray_result *result)
{
 s_bsp_trace_result *hit = &result->hit;
 bool found = false;
 s_iterator iterator;
 hit->fraction = FLT_MAX;
 collision_model_bsp_iterator_initialize((dword)lookup->tag_b, (s_mix_output *)&iterator,
  (s_mix_source *)lookup->tag_a, (signed char *)lookup->pointer_a);
 while (iterator.advance())
 {
  dword position = iterator.position;
  long node = iterator.position & 0xff;
  transform4x3f inverse;
  matrix4x3_invert((const transform4x3f *)lookup->pointer_b + node, &inverse);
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
