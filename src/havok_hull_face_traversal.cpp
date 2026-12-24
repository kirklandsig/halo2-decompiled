// @flags /O2 /GL-
// The penetration hull uses face planes to locate the projection of the origin and to
// start the search for the edges around the faces to replace.

#include <xmmintrin.h>

struct s_havok_face_walk_stop
{
	char value;
	s_havok_face_walk_stop() {}
	s_havok_face_walk_stop(bool input) : value(input) {}
	operator bool() const { return value != 0; }
};

struct s_havok_penetration_hull_face;

struct s_havok_hull_half_edge
{
	__m128 const *vertex;
	s_havok_hull_half_edge const *next;
	s_havok_hull_half_edge const *twin;
	s_havok_penetration_hull_face *face;
};

struct s_havok_penetration_hull_face
{
	__m128 normal;
	float distance;
	s_havok_hull_half_edge edges[3];
	char mark;

	void havok_hull_compute_face_plane();
};

class c_havok_hull_clipping_plane
{
public:
	int havok_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const;
};

class c_havok_penetration_hull
{
public:
	float low;
	float high;

	void clear_marks();
	int havok_hull_collect_horizon_edges(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point);
	s_havok_penetration_hull_face *havok_hull_walk_to_projection(s_havok_penetration_hull_face *start);
	int havok_hull_find_horizon(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point);
};

// The cross product of two edges gives the plane normal after normalization.
// Projecting the first vertex onto that normal gives the signed distance from the origin.
// @retail 0x30a9d0
void s_havok_penetration_hull_face::havok_hull_compute_face_plane()
{
	__m128 const second_vertex = *edges[1].vertex;
	__m128 const a = _mm_sub_ps(*edges[0].vertex, second_vertex);
	__m128 const b = _mm_sub_ps(second_vertex, *edges[2].vertex);
	normal = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
	__m128 const value = normal;
	__m128 const squares = _mm_mul_ps(value, value);
	__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	normal = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), normal);
	__m128 const product = _mm_mul_ps(normal, *edges[0].vertex);
	float d;
	_mm_store_ss(&d, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	distance = d;
}

// Skip the entry edge and cross only if the origin projects outside an edge by enough
// to give a side value below -0.0001. For a positive starting distance, skip neighbors below
// 90 percent of that distance. Stop on revisiting a face marked 3 or when no edge qualifies.
// @retail 0x30aac0
s_havok_penetration_hull_face *c_havok_penetration_hull::havok_hull_walk_to_projection(s_havok_penetration_hull_face *start)
{
	clear_marks();
	s_havok_penetration_hull_face *face = start;
	s_havok_hull_half_edge const *entered = 0;
	s_havok_face_walk_stop done = false;
	while (!done)
	{
		face->mark = 3;
		int i;
		for (i = 0; i < 3; i++)
		{
			s_havok_hull_half_edge const *edge = &face->edges[i];
			if (edge == entered)
			{
				continue;
			}
			__m128 const &a = *edge->vertex;
			__m128 const d = _mm_sub_ps(*edge->next->vertex, a);
			__m128 const n = face->normal;
			__m128 const c = _mm_sub_ps(
				_mm_mul_ps(_mm_shuffle_ps(d, d, 0xc9), _mm_shuffle_ps(n, n, 0xd2)),
				_mm_mul_ps(_mm_shuffle_ps(d, d, 0xd2), _mm_shuffle_ps(n, n, 0xc9)));
			__m128 const p = _mm_mul_ps(c, a);
			float side;
			_mm_store_ss(&side, _mm_add_ss(_mm_shuffle_ps(p, p, 0xaa), _mm_add_ss(_mm_shuffle_ps(p, p, 0x55), p)));
			if (side < -1e-4f)
			{
				s_havok_penetration_hull_face *neighbour = edge->twin->face;
				if (!(start->distance > 0.0f) || !(start->distance * 0.9f > neighbour->distance))
				{
					entered = face->edges[i].twin;
					face = neighbour;
					done = neighbour->mark == 3;
					break;
				}
			}
		}
		if (i != 3)
		{
			continue;
		}
		break;
	}
	return face;
}

// Start with a lower bound of 0.00001 and the largest finite upper bound.
// Return 2 if the starting projection fails to exceed the lower bound or clipping empties the interval.
// @retail 0x30abe0
int c_havok_penetration_hull::havok_hull_find_horizon(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point)
{
	*found = 0;
	*count = 0;
	high = 3.40282347e+38f;
	low = 1e-05f;
	char const mark = (char)((c_havok_hull_clipping_plane const *)face)->havok_hull_clip_projection_interval(point, &low, &high);
	face->mark = mark;
	if (mark == 1)
	{
		return havok_hull_collect_horizon_edges(count, found, face, point);
	}
	return 2;
}
