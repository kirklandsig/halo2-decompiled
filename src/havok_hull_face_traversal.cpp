// @flags /O2 /GL-
// Havok (third-party physics library): walking from face to face across a
// hull's triangles, leaving each face by an edge that the point lies outside
// of, until no edge leads on or a face is reached twice.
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

// a face seen as the plane that narrows an interval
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

// the face's plane from its three vertices: the unit normal of the edges'
// cross product, and the distance along it of the first vertex
// @retail 0x30a9d0
void s_havok_penetration_hull_face::havok_hull_compute_face_plane()
{
	__m128 const v1 = *edges[1].vertex;
	__m128 const a = _mm_sub_ps(*edges[0].vertex, v1);
	__m128 const b = _mm_sub_ps(v1, *edges[2].vertex);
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

// Walks across neighboring faces toward the triangle containing the projection of the origin.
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

// starts the walk from a face with the whole interval ahead of the point;
// 2 when the face itself rules the interval out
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
