// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "segment_sphere.h"
#include "real_math_types.h"
#include "globals.h"
#include "projection_axis.h"
#include <xmmintrin.h>

struct s_bsp3d;

struct s_bsp_surface_boundary
{
	word field_0;
	word first_edge_index;
	long field_4;
};

struct s_bsp_surface_edge
{
	word endpoints[2];
	word next_edge_indices[2];
	short field_8;
	short reverse_surface_index;
};

struct s_bsp_surface_vertex
{
	point3f position;
	long field_c;
};

struct s_bsp_surface_geometry
{
	byte field_0[0x2c];
	s_bsp_surface_boundary *surfaces;
	long field_30;
	s_bsp_surface_edge *edges;
	long field_38;
	s_bsp_surface_vertex *vertices;
};

// Copies vertex positions in order around a surface and returns the number written.
// @retail 0x1ddda0
short collision_bsp_get_surface_vertices(s_bsp3d const *arg_0, long arg_1, point3f *arg_2)
{
	(void)&arg_1;
	(void)&arg_2;
	short local_3 = 0;
	s_bsp_surface_geometry const *local_0 = (s_bsp_surface_geometry const *)arg_0;
	long local_1 = local_0->surfaces[arg_1].first_edge_index;
	long local_2 = local_1;
	do
	{
		s_bsp_surface_edge const *local_4 = &local_0->edges[local_2];
		bool local_5 = local_4->reverse_surface_index == arg_1;
		arg_2[local_3++] = local_0->vertices[local_4->endpoints[local_5]].position;
		local_2 = local_4->next_edge_indices[local_5];
	} while (local_2 != local_1);
	return local_3;
}

struct s_bsp_collision_surface
{
 word plane_index;
 word first_edge_index;
 byte flags;
 byte breakable_index;
 short material_index;
};

// Tests whether a projected point lies inside a surface, rejecting broken surfaces when a mask is supplied.
// @retail 0x1debd0
bool collision_bsp_is_inside_surface(dword const *arg_1, s_bsp3d const *arg_0, short arg_2, long arg_3,
 short arg_4, bool arg_5, point2f const *arg_6)
{
 s_bsp_surface_geometry const *local_0 = (s_bsp_surface_geometry const *)arg_0;
 s_bsp_collision_surface const *local_1 = &((s_bsp_collision_surface const *)local_0->surfaces)[arg_3];
 if (arg_1 && (local_1->flags & 8) && (short)local_1->breakable_index < arg_2 &&
  !(arg_1[local_1->breakable_index >> 5] & (1 << (local_1->breakable_index & 31))))
  return false;

 long local_4 = local_1->first_edge_index;
 long local_5 = local_4;
 do
 {
  s_bsp_surface_edge const *local_9 = &local_0->edges[local_5];
  bool local_10 = local_9->reverse_surface_index == arg_3;
  point3f const *local_11 = &local_0->vertices[local_9->endpoints[local_10]].position;
  point3f const *local_16 = &local_0->vertices[local_9->endpoints[!local_10]].position;
  point2f local_12 = { local_11->n[g_projection_axis_order_table[arg_4 * 2 + arg_5][0]], local_11->n[g_projection_axis_order_table[arg_4 * 2 + arg_5][1]] };
  point2f local_15 = { local_16->n[g_projection_axis_order_table[arg_4 * 2 + arg_5][0]], local_16->n[g_projection_axis_order_table[arg_4 * 2 + arg_5][1]] };
  point2f local_14;
  vector2d_from_points2d(&local_12, arg_6, &local_14);
  point2f local_17;
  vector2d_from_points2d(&local_12, &local_15, &local_17);
  if (local_14.x * local_17.y - local_17.x * local_14.y > 0.0f)
   return false;
  local_5 = local_9->next_edge_indices[local_10];
 } while (local_5 != local_4);
 return true;
}

struct s_bsp_collision_leaf
{
 byte flags;
 byte plane_reference_count;
 word first_plane_reference;
};
struct s_bsp_plane_reference
{
 short plane_index;
 short bsp2d_node_index;
};
struct s_bsp_leaf_planes
{
 byte field_0[0xc];
 plane3f *planes;
 long field_10;
 s_bsp_collision_leaf *leaf_cells;
 long field_18;
 s_bsp_plane_reference *plane_references;
};
/* whether the plane's normal points along the positive axis */
PRIVATE inline bool plane3f_axis_positive(plane3f const *plane, short axis)
{
 return ((real const *)plane)[axis] > 0.0f;
}

struct s_collision_bsp2d_tree;
long collision_bsp2d_find_surface(s_collision_bsp2d_tree *tree, long index, point2f const *point);

// Projects the crossing point into a leaf plane and finds its surface, optionally checking the boundary.
// @retail 0x1dea00
long collision_bsp_find_leaf_surface(s_bsp3d const *arg_0, long arg_1, point3f const *arg_6,
 vector3f const *arg_7, short arg_2, dword const *arg_3, long arg_4, real arg_5, bool arg_8)
{
 s_bsp_leaf_planes const *local_0 = (s_bsp_leaf_planes const *)arg_0;
 s_bsp_collision_leaf const *local_1 = &local_0->leaf_cells[arg_1];
 long local_2 = local_1->first_plane_reference;
 long local_3 = local_2 + local_1->plane_reference_count;
 for (; local_2 < local_3; ++local_2)
 {
  s_bsp_plane_reference const *local_4 = &local_0->plane_references[local_2];
  long local_15 = local_4->plane_index;
  if ((local_15 & 0x7fff) == arg_4)
  {
   plane3f const *local_5 = &local_0->planes[arg_4];
   short local_9 = vector3f_projection_axis(&local_5->n);
   bool local_10 = plane3f_axis_positive(local_5, local_9) != ((local_15 & 0x8000) != 0);
   point3f local_11;
   local_11.x = arg_7->i * arg_5 + arg_6->x;
   local_11.y = arg_7->j * arg_5 + arg_6->y;
   local_11.z = arg_7->k * arg_5 + arg_6->z;
   point2f local_13 = { ((real *)&local_11)[g_projection_axis_order_table[local_9 * 2 + local_10][0]], ((real *)&local_11)[g_projection_axis_order_table[local_9 * 2 + local_10][1]] };
   long local_14 = collision_bsp2d_find_surface((s_collision_bsp2d_tree *)((byte *)arg_0 + 0x20), local_4->bsp2d_node_index, &local_13);
   if (!arg_8 || collision_bsp_is_inside_surface(arg_3, arg_0, arg_2, local_14, local_9, local_10, &local_13))
    return local_14;
  }
 }
 return NONE;
}

struct s_bsp_collision_node
{
 short plane_index;
 byte children[6];
};
struct s_bsp_collision_tree
{
 long field_0;
 s_bsp_collision_node *nodes;
 long field_8;
 plane3f *planes;
 long field_10;
 s_bsp_collision_leaf *leaf_cells;
 long field_18;
 s_bsp_plane_reference *plane_references;
 byte field_20[0xc];
 s_bsp_collision_surface *surfaces;
};
struct s_bsp_trace_result
{
 real fraction;
 plane3f const *plane;
 long leaf_index;
 long surface_index;
 long plane_index;
 byte surface_flags;
 byte breakable_index;
 short material_index;
 long leaf_count;
 long leaf_indices[256];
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

PRIVATE __forceinline real vector3f_dot_product(vector3f const *arg_0, vector3f const *arg_1)
{
 return arg_0->k * arg_1->k + arg_0->j * arg_1->j + arg_0->i * arg_1->i;
}

// A match: the inline dot product's arguments are in retail's order. The dot
// product is symmetric, so the value is unchanged; the i terms' operands in
// the expanded body are what the compiler had to see swapped.
// @retail 0x1de6d0
bool __stdcall collision_bsp_trace_node(s_bsp_trace_context *arg_0, long arg_1, real arg_2, real arg_3)
{
 while (!(arg_1 & 0x800000))
 {
  s_bsp_collision_node const *local_0 = &arg_0->geometry->nodes[arg_1 & 0x7fffff];
  plane3f const *local_1 = &arg_0->geometry->planes[local_0->plane_index];
  real local_2 = local_1->k * arg_0->origin->z + local_1->j * arg_0->origin->y + local_1->i * arg_0->origin->x - local_1->d;
  real local_3 = vector3f_dot_product(&local_1->n, arg_0->direction);
  real local_15 = local_3 * arg_2 + local_2;
  real local_16 = local_3 * arg_3 + local_2;
  bool local_4 = local_15 >= 0.0f;
  bool local_5 = local_16 >= 0.0f;
  if (local_4 != local_5)
  {
   bool local_6 = local_3 > 0.0f;
   bool local_17 = !local_6;
   real local_7 = -(local_2 / local_3);
   if (collision_bsp_trace_node(arg_0, *(long const *)&local_0->children[local_17 * 3 - 1] >> 8, arg_2, local_7)) return true;
   if (local_7 >= arg_0->hit_output->fraction) return false;
   arg_0->crossing_plane_index = local_0->plane_index;
   arg_2 = local_7;
   arg_1 = *(long const *)&local_0->children[local_6 * 3 - 1] >> 8;
  }
  else
   arg_1 = *(long const *)&local_0->children[local_4 * 3 - 1] >> 8;
 }
 long local_8 = NONE;
 byte local_9 = 3;
 bool local_10 = false;
 if (arg_1 != NONE)
 {
  local_8 = arg_1 & 0x7fffff;
  local_9 = (arg_0->geometry->leaf_cells[local_8].flags & 1) ? 2 : 1;
 }
 dword local_11 = arg_0->flags;
 long local_12 = NONE;
 if ((local_11 & 1) && (arg_0->previous_leaf_state == 1 || arg_0->previous_leaf_state == 2) && local_9 == 3)
  local_12 = arg_0->previous_leaf_index;
 else if ((local_11 & 2) && arg_0->previous_leaf_state == 3 && (local_9 == 1 || local_9 == 2))
  local_12 = local_8;
 else if (!(local_11 & 4) && arg_0->previous_leaf_state == 2 && local_9 == 2)
 {
  local_12 = (local_11 & 1) ? arg_0->previous_leaf_index : local_8;
  local_10 = true;
 }
 if (local_12 != NONE)
 {
  long local_13 = collision_bsp_find_leaf_surface((s_bsp3d const *)arg_0->geometry, local_12, arg_0->origin,
   arg_0->direction, arg_0->breakable_surface_count, arg_0->breakable_surface_mask, arg_0->crossing_plane_index, arg_2, local_10);
  if (local_13 != NONE)
  {
   s_bsp_collision_surface const *local_14 = &arg_0->geometry->surfaces[local_13];
   if (!((local_14->flags & 2) && (local_11 & 8)) && !((local_14->flags & 8) && (local_11 & 0x10)))
   {
    arg_0->hit_output->fraction = arg_2;
    arg_0->hit_output->plane = &arg_0->geometry->planes[arg_0->crossing_plane_index];
    arg_0->hit_output->leaf_index = local_12;
    arg_0->hit_output->surface_index = local_13;
    arg_0->hit_output->plane_index = (short)local_14->plane_index;
    arg_0->hit_output->surface_flags = local_14->flags;
    arg_0->hit_output->breakable_index = local_14->breakable_index;
    arg_0->hit_output->material_index = local_14->material_index;
    return true;
   }
  }
 }
 if (local_8 != NONE)
 {
  if (arg_0->hit_output->leaf_count < 256)
   arg_0->hit_output->leaf_indices[arg_0->hit_output->leaf_count++] = local_8;
  else
   arg_0->hit_output->leaf_indices[255] = local_8;
 }
 arg_0->previous_leaf_index = local_8;
 arg_0->previous_leaf_state = local_9;
 return false;
}

struct s_bsp_index_list
{
 long count;
 long indices[256];
};
struct s_bsp_sphere_hits
{
 s_bsp_index_list surfaces;
 s_bsp_index_list edges;
 s_bsp_index_list vertices;
 s_bsp_index_list touched_leaves;
};
struct s_bsp_sphere_query
{
 s_bsp_surface_geometry const *geometry;
 short breakable_surface_count;
 dword const *breakable_surface_mask;
 point3f const *center;
 real radius;
 s_bsp_sphere_hits *hits;
 long straddled_plane_count;
 long plane_stack[128];
 short dominant_axis;
 char projection_side;
 bool stop_at_first_leaf;
 point2f projected_center;
};

PRIVATE inline void collision_bsp_record_vertex(s_bsp_sphere_hits *arg_0, long arg_1)
{
 for (short local_0 = 0; local_0 < arg_0->vertices.count; ++local_0)
  if (arg_0->vertices.indices[local_0] == arg_1) return;
 if (arg_0->vertices.count < 256)
  arg_0->vertices.indices[arg_0->vertices.count++] = arg_1;
}

PRIVATE inline void collision_bsp_record_edge(s_bsp_sphere_hits *arg_0, long arg_1)
{
 for (short local_0 = 0; local_0 < arg_0->edges.count; ++local_0)
  if (arg_0->edges.indices[local_0] == arg_1) return;
 if (arg_0->edges.count < 256)
  arg_0->edges.indices[arg_0->edges.count++] = arg_1;
}

PRIVATE inline void collision_bsp_record_surface(s_bsp_sphere_hits *arg_0, long arg_1)
{
 for (short local_0 = 0; local_0 < arg_0->surfaces.count; ++local_0)
  if (arg_0->surfaces.indices[local_0] == arg_1) return;
 if (arg_0->surfaces.count < 256)
  arg_0->surfaces.indices[arg_0->surfaces.count++] = arg_1;
}

PRIVATE inline real point3f_distance_squared(point3f const *arg_0, point3f const *arg_1)
{
 real local_0;
 real *local_1 = &local_0;
 __asm
 {
  mov eax, local_1
  mov ecx, arg_0
  movss xmm0, dword ptr [ecx]
  movhps xmm0, qword ptr [ecx + 4]
  mov ecx, arg_1
  movss xmm1, dword ptr [ecx]
  movhps xmm1, qword ptr [ecx + 4]
  subps xmm0, xmm1
  mulps xmm0, xmm0
  movss xmm2, xmm0
  shufps xmm0, xmm0, 0x0e
  addss xmm2, xmm0
  shufps xmm0, xmm0, 0x39
  addss xmm2, xmm0
  movss dword ptr [eax], xmm2
 }
 return local_0;
}

/* projects a point onto the plane of side axis * 2 + side (src/polygon_clip_and_projection.cpp); retail
   inlines it into 0x1de2c0 and collision_bsp_walk_sphere */
real *point3f_project_along_axis(real const *point, short axis, byte side, real *out);

// Collects a surface and any intersecting edges and vertices when the sphere touches the polygon.
// @retail 0x1de2c0
void collision_bsp_collect_surface_hits(s_bsp_sphere_query *arg_0, long arg_1)
{
 s_bsp_collision_surface const *local_0 = &((s_bsp_collision_surface const *)arg_0->geometry->surfaces)[arg_1];
 if ((local_0->flags & 8) && (short)local_0->breakable_index < arg_0->breakable_surface_count &&
  !(arg_0->breakable_surface_mask[local_0->breakable_index >> 5] & (1 << (local_0->breakable_index & 31)))) return;
 bool local_1 = false;
 real local_2 = arg_0->radius * arg_0->radius;
 long local_3 = local_0->first_edge_index;
 do
 {
  s_bsp_surface_edge const *local_4 = &arg_0->geometry->edges[local_3];
  bool local_5 = local_4->reverse_surface_index == arg_1;
  long local_6 = local_4->endpoints[local_5];
  point3f const *local_26 = &arg_0->geometry->vertices[local_6].position;
  if (point3f_distance_squared(local_26, arg_0->center) <= local_2)
  {
   collision_bsp_record_vertex(arg_0->hits, local_6);
   local_1 = true;
  }
  local_3 = local_4->next_edge_indices[local_5];
 } while (local_3 != local_0->first_edge_index);
 local_3 = local_0->first_edge_index;
 do
 {
  s_bsp_surface_edge const *local_7 = &arg_0->geometry->edges[local_3];
  bool local_8 = local_7->reverse_surface_index == arg_1;
  point3f const *local_9 = &arg_0->geometry->vertices[local_7->endpoints[local_8]].position;
  point3f const *local_10 = &arg_0->geometry->vertices[local_7->endpoints[!local_8]].position;
  vector3f local_11;
  local_11.i = local_10->x - local_9->x;
  local_11.j = local_10->y - local_9->y;
  local_11.k = local_10->z - local_9->z;
  if (segment_intersects_sphere(local_9, &local_11, arg_0->center, arg_0->radius))
  {
   collision_bsp_record_edge(arg_0->hits, local_3);
   local_1 = true;
  }
  local_3 = local_7->next_edge_indices[local_8];
 } while (local_3 != local_0->first_edge_index);
 if (!local_1)
 {
  long local_14 = local_0->first_edge_index;
  s_bsp_surface_edge const *local_12 = arg_0->geometry->edges;
  s_bsp_surface_vertex const *local_13 = arg_0->geometry->vertices;
  long local_15 = local_14;
  do
  {
   s_bsp_surface_edge const *local_19 = &local_12[local_15];
   bool local_20 = local_19->reverse_surface_index == arg_1;
   volatile long local_26 = local_20;
   byte local_27 = arg_0->projection_side;
   real const *local_21 = (real const *)&local_13[local_19->endpoints[local_20]].position;
   real const *local_24 = (real const *)&local_13[local_19->endpoints[!local_20]].position;
   long local_22 = *(short const volatile *)&arg_0->dominant_axis * 2 + local_27;
   point2f local_23 = { local_21[g_projection_axis_order_table[local_22][0]], local_21[g_projection_axis_order_table[local_22][1]] };
   point2f local_25;
   point3f_project_along_axis(local_24, arg_0->dominant_axis, arg_0->projection_side, &local_25.x);
   point2f local_28;
   point2f local_29;
   vector2d_from_points2d(&arg_0->projected_center, &local_23, &local_28);
   vector2d_from_points2d(&arg_0->projected_center, &local_25, &local_29);
   if (local_28.x * local_29.y - local_29.x * local_28.y < 0.0f) return;
   local_15 = local_19->next_edge_indices[local_26];
  } while (local_15 != local_14);
 }
 collision_bsp_record_surface(arg_0->hits, arg_1);
}

struct s_bsp_planar_node
{
 real normal_x;
 real normal_y;
 real distance;
 short negative_child_index;
 short positive_child_index;
};

// Visits both sides of each planar split within the sphere radius and tests the candidate surfaces.
// @retail 0x1de220
void __stdcall collision_bsp_walk_projected_sphere(s_bsp_sphere_query *arg_0, long arg_1)
{
 while (!(arg_1 & 0x8000))
 {
  s_bsp_planar_node const *local_0 = &(*(s_bsp_planar_node const **)((byte const *)arg_0->geometry + 0x24))[arg_1 & 0x7fff];
  real local_1 = local_0->normal_y * arg_0->projected_center.y + local_0->normal_x * *(real const volatile *)&arg_0->projected_center.x - local_0->distance;
  bool local_2 = local_1 <= arg_0->radius;
  bool local_3 = local_1 >= 0.0f - arg_0->radius;
  if (local_2) collision_bsp_walk_projected_sphere(arg_0, local_0->negative_child_index);
  if (!local_3) return;
  arg_1 = local_0->positive_child_index;
 }
 collision_bsp_collect_surface_hits(arg_0, arg_1 & 0x7fff);
}

struct s_slot_entry_list;
struct s_collision_bsp_test_vector_result;

// Traces a segment up to a given fraction and reports the first hit and the leaves visited.
// @retail 0x1de630
bool collision_bsp_trace_segment(dword arg_0, s_slot_entry_list *arg_1, s_collision_bsp_test_vector_result *arg_2,
 real arg_3, long arg_4, byte const *arg_5, point3f const *arg_6, vector3f const *arg_7)
{
 (void)&arg_4; (void)&arg_5; (void)&arg_6; (void)&arg_7;
 s_bsp_trace_context local_0;
 local_0.flags = arg_0;
 local_0.geometry = (s_bsp_collision_tree const *)arg_1;
 local_0.breakable_surface_count = (short)arg_4;
 local_0.breakable_surface_mask = (dword const *)arg_5;
 local_0.origin = arg_6;
 local_0.direction = arg_7;
 local_0.hit_output = (s_bsp_trace_result *)arg_2;
 ((s_bsp_trace_result *)arg_2)->fraction = arg_3 < 0.0f ? 0.0f : arg_3;
 ((s_bsp_trace_result *)arg_2)->leaf_count = 0;
 local_0.previous_leaf_index = NONE;
 local_0.previous_leaf_state = 0;
 local_0.crossing_plane_index = NONE;
 real local_1 = arg_3 < 0.0f ? 0.0f : (arg_3 > 1.0f ? 1.0f : arg_3);
 return collision_bsp_trace_node(&local_0, 0, 0.0f, local_1);
}

PRIVATE __forceinline bool collision_bsp_query_has_plane(s_bsp_sphere_query const *arg_0, long arg_1)
{
 for (short local_0 = 0; local_0 < arg_0->straddled_plane_count; ++local_0)
  if (arg_0->plane_stack[local_0] == arg_1) return true;
 return false;
}

// Visits leaves within the sphere and optionally checks their surfaces for intersections.
// @retail 0x1ddea0
void __stdcall collision_bsp_walk_sphere(s_bsp_sphere_query *arg_0, long arg_1)
{
 (void)&arg_0; (void)&arg_1;
 s_bsp_collision_tree const *local_0 = (s_bsp_collision_tree const *)arg_0->geometry;
 if (!(arg_1 & 0x800000))
 {
  s_bsp_collision_node const *local_1 = &local_0->nodes[arg_1];
  long local_2 = *(long const *)&local_1->children[-1] >> 8;
  long local_3 = *(long const *)&local_1->children[2] >> 8;
  if (!(local_2 & 0x800000)) _mm_prefetch((char const *)&local_0->nodes[local_2], _MM_HINT_NTA);
  else if (local_2 != NONE) _mm_prefetch((char const *)&local_0->leaf_cells[local_2 & 0x7fffff], _MM_HINT_NTA);
  if (!(local_3 & 0x800000)) _mm_prefetch((char const *)&local_0->nodes[local_3], _MM_HINT_NTA);
  else if (local_3 != NONE) _mm_prefetch((char const *)&local_0->leaf_cells[local_3 & 0x7fffff], _MM_HINT_NTA);
  plane3f const *local_5 = &local_0->planes[local_1->plane_index];
  real local_6 = local_5->k * arg_0->center->z + local_5->j * arg_0->center->y + local_5->i * arg_0->center->x - local_5->d;
  bool local_7 = local_6 < arg_0->radius;
  bool local_8 = local_6 > 0.0f - arg_0->radius;
  if (local_8 && local_7)
  {
   arg_0->plane_stack[arg_0->straddled_plane_count++] = local_1->plane_index | 0xffff8000;
   collision_bsp_walk_sphere(arg_0, local_2);
   if (arg_0->stop_at_first_leaf && arg_0->hits->touched_leaves.count > 0) return;
   --arg_0->straddled_plane_count;
   arg_0->plane_stack[arg_0->straddled_plane_count++] = (word)local_1->plane_index & 0x7fff;
   collision_bsp_walk_sphere(arg_0, local_3);
   if (arg_0->stop_at_first_leaf && arg_0->hits->touched_leaves.count > 0) return;
   --arg_0->straddled_plane_count;
  }
  else
  {
   collision_bsp_walk_sphere(arg_0, *(long const *)&local_1->children[local_8 * 3 - 1] >> 8);
   /* the same stop test as after the other two calls; it does nothing here, but
      without it the compiler turns this last call into a jump back to the top,
      where retail keeps a real call */
   if (arg_0->stop_at_first_leaf && arg_0->hits->touched_leaves.count > 0) return;
  }
 }
 else if (arg_1 != NONE)
 {
  long local_9 = arg_1 & 0x7fffff;
  s_bsp_collision_leaf const *local_10 = &local_0->leaf_cells[local_9];
  if (arg_0->hits->touched_leaves.count < 256)
   arg_0->hits->touched_leaves.indices[arg_0->hits->touched_leaves.count++] = local_9;
  if (arg_0->stop_at_first_leaf) return;
  for (long local_11 = local_10->first_plane_reference; local_11 < local_10->first_plane_reference + local_10->plane_reference_count; ++local_11)
  {
   s_bsp_collision_tree const *local_12 = (s_bsp_collision_tree const *)arg_0->geometry;
   s_bsp_plane_reference const *local_13 = &local_12->plane_references[local_11];
   if (collision_bsp_query_has_plane(arg_0, local_13->plane_index))
   {
    plane3f const *local_15 = &local_12->planes[local_13->plane_index & 0x7fff];
    real local_16 = local_15->k * arg_0->center->z + local_15->j * arg_0->center->y + local_15->i * arg_0->center->x - local_15->d;
    real local_17 = 0.0f - local_16;
    point3f local_18;
    local_18.x = local_17 * local_15->i + arg_0->center->x;
    local_18.y = local_17 * local_15->j + arg_0->center->y;
    local_18.z = local_15->k * local_17 + arg_0->center->z;
    real local_19 = (real)fabs(local_15->i);
    real local_20 = (real)fabs(local_15->j);
    real local_21 = (real)fabs(local_15->k);
    short local_22;
    if (local_21 >= local_20 && local_21 >= local_19) local_22 = 2;
    else if (local_20 >= local_19) local_22 = 1;
    else local_22 = 0;
    arg_0->dominant_axis = local_22;
    arg_0->projection_side = plane3f_axis_positive(local_15, local_22) != ((local_13->plane_index & 0x8000) != 0);
    point3f_project_along_axis(local_18.n, local_22, arg_0->projection_side, &arg_0->projected_center.x);
    collision_bsp_walk_projected_sphere(arg_0, local_13->bsp2d_node_index);
   }
  }
 }
}

// Gathers intersected BSP features and leaves and reports whether the sphere touches any geometry.
// @retail 0x1dde10
bool collision_bsp_sphere_gather_hits(s_bsp3d const *arg_0, short arg_1, dword const *arg_2,
 point3f const *arg_3, real arg_4, s_bsp_sphere_hits *arg_5)
{
 (void)&arg_3; (void)&arg_4;
 s_bsp_sphere_query local_0;
 local_0.geometry = (s_bsp_surface_geometry const *)arg_0;
 local_0.breakable_surface_count = arg_1;
 local_0.breakable_surface_mask = arg_2;
 local_0.center = arg_3;
 local_0.radius = arg_4;
 local_0.hits = arg_5;
 local_0.straddled_plane_count = 0;
 local_0.stop_at_first_leaf = false;
 arg_5->touched_leaves.count = 0;
 arg_5->surfaces.count = 0;
 arg_5->edges.count = 0;
 arg_5->vertices.count = 0;
 collision_bsp_walk_sphere(&local_0, 0);
 return arg_5->surfaces.count > 0 || arg_5->edges.count > 0 || arg_5->vertices.count > 0;
}
