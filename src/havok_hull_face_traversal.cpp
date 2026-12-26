// @flags /O2 /GL-
// The penetration hull uses face planes to locate the projection of the origin and to
// start the search for the edges around the faces to replace.

#include <xmmintrin.h>

enum
{
	k_havok_hull_face_edge_count = 3
};

enum
{
	_havok_hull_face_mark_above_low = 1,
	_havok_hull_face_mark_visited = 3
};

enum
{
	_havok_hull_result_failed = 2
};

enum
{
	k_shuffle_xxxx = 0,
	k_shuffle_yyyy = 0x55,
	k_shuffle_zzzz = 0xaa,
	k_shuffle_yzxw = 0xc9,
	k_shuffle_zxyw = 0xd2
};

#define k_havok_hull_edge_outside_threshold -1e-4f
#define k_havok_hull_walk_min_distance_ratio 0.9f
#define k_havok_hull_max_distance 3.40282347e+38f
#define k_havok_hull_plane_margin 1e-05f

struct s_havok_face_walk_stop
{
	char value;
	s_havok_face_walk_stop() {}
	s_havok_face_walk_stop(bool input) : value(input) {}
	operator bool() const
	{
		return value != 0;
	}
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
	s_havok_hull_half_edge edges[k_havok_hull_face_edge_count];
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
	__m128 const first_edge = _mm_sub_ps(*edges[0].vertex, second_vertex);
	__m128 const second_edge = _mm_sub_ps(second_vertex, *edges[2].vertex);
	normal = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(first_edge, first_edge, k_shuffle_yzxw), _mm_shuffle_ps(second_edge, second_edge, k_shuffle_zxyw)),
		_mm_mul_ps(_mm_shuffle_ps(first_edge, first_edge, k_shuffle_zxyw), _mm_shuffle_ps(second_edge, second_edge, k_shuffle_yzxw)));
	__m128 const unnormalized_normal = normal;
	__m128 const squares = _mm_mul_ps(unnormalized_normal, unnormalized_normal);
	__m128 const length_squared = _mm_add_ss(
		_mm_shuffle_ps(squares, squares, k_shuffle_zzzz),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_yyyy), squares));

	// Refine the reciprocal square root once before scaling the normal.
	__m128 const inverse_length = _mm_rsqrt_ss(length_squared);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f),
		_mm_mul_ss(_mm_mul_ss(length_squared, inverse_length), inverse_length));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length), correction);
	normal = _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_xxxx), normal);
	__m128 const product = _mm_mul_ps(normal, *edges[0].vertex);
	float plane_distance;
	_mm_store_ss(&plane_distance, _mm_add_ss(
		_mm_shuffle_ps(product, product, k_shuffle_zzzz),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_yyyy), product)));
	distance = plane_distance;
}

// Clear the face marks and horizon edges. Cross the first edge whose side value is below -0.0001,
// skipping the entry edge.
// If the starting face has positive distance, each neighbor must retain at least 90 percent
// of that starting distance. Return the first face revisited or the face with no qualifying edge.
// @retail 0x30aac0
s_havok_penetration_hull_face *c_havok_penetration_hull::havok_hull_walk_to_projection(s_havok_penetration_hull_face *start)
{
	clear_marks();
	s_havok_penetration_hull_face *face = start;
	s_havok_hull_half_edge const *entered = 0;
	s_havok_face_walk_stop done = false;
	while (!done)
	{
		face->mark = _havok_hull_face_mark_visited;
		int i;
		for (i = 0; i < k_havok_hull_face_edge_count; i++)
		{
			s_havok_hull_half_edge const *edge = &face->edges[i];
			if (edge == entered)
			{
				continue;
			}
			__m128 const &edge_start = *edge->vertex;
			__m128 const edge_vector = _mm_sub_ps(*edge->next->vertex, edge_start);
			__m128 const face_normal = face->normal;
			__m128 const outward_edge_normal = _mm_sub_ps(
				_mm_mul_ps(_mm_shuffle_ps(edge_vector, edge_vector, k_shuffle_yzxw),
					_mm_shuffle_ps(face_normal, face_normal, k_shuffle_zxyw)),
				_mm_mul_ps(_mm_shuffle_ps(edge_vector, edge_vector, k_shuffle_zxyw),
					_mm_shuffle_ps(face_normal, face_normal, k_shuffle_yzxw)));
			__m128 const dot_terms = _mm_mul_ps(outward_edge_normal, edge_start);
			float side;
			// A negative dot product puts the origin outside this edge.
			_mm_store_ss(&side, _mm_add_ss(
				_mm_shuffle_ps(dot_terms, dot_terms, k_shuffle_zzzz),
				_mm_add_ss(_mm_shuffle_ps(dot_terms, dot_terms, k_shuffle_yyyy), dot_terms)));
			if (side < k_havok_hull_edge_outside_threshold)
			{
				s_havok_penetration_hull_face *neighbour = edge->twin->face;
				if (!(start->distance > 0.0f) || !(start->distance * k_havok_hull_walk_min_distance_ratio > neighbour->distance))
				{
					entered = face->edges[i].twin;
					face = neighbour;
					done = neighbour->mark == _havok_hull_face_mark_visited;
					break;
				}
			}
		}
		if (i != k_havok_hull_face_edge_count)
		{
			continue;
		}
		break;
	}
	return face;
}

// Project the new point's displacement from each face onto that face's normal.
// The starting face must exceed the plane margin. All later tests share the interval
// narrowed by the faces already visited. The search can discard faces even on failure.
// @retail 0x30abe0
int c_havok_penetration_hull::havok_hull_find_horizon(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point)
{
	*found = 0;
	*count = 0;
	high = k_havok_hull_max_distance;
	low = k_havok_hull_plane_margin;
	char const mark = (char)((c_havok_hull_clipping_plane const *)face)->havok_hull_clip_projection_interval(point, &low, &high);
	face->mark = mark;
	if (mark == _havok_hull_face_mark_above_low)
	{
		return havok_hull_collect_horizon_edges(count, found, face, point);
	}
	return _havok_hull_result_failed;
}
