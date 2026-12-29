// @flags /O2 /GL-
// The horizon separates faces to replace from those that stay on the penetration hull.
// Each shared edge has two twins, one running in each direction on the adjoining faces.
// Each boundary vertex records its outgoing edge so the new triangles can follow the loop.

#include "physlib_penetration_hull.h"

enum
{
	_physlib_hull_result_ok = 0,
	_physlib_hull_result_failed = 2
};

#define k_physlib_hull_max_distance 3.40282347e+38f

// Reset both the face marks and the outgoing horizon edges before another walk.
// @retail 0x30a810
void c_physlib_penetration_hull::clear_face_marks_and_horizon_edges()
{
	int i;
	for (i = 0; i < face_count; i++)
	{
		faces[i].mark = _physlib_hull_face_mark_unvisited;
	}
	for (i = 0; i < vertex_count; i++)
	{
		vertices[i].horizon_edge = 0;
	}
}

// Collects horizon edges from surviving neighbors and returns zero on success.
// The caller sets *count and *found to zero before the first call.
// Each edge increments *count and becomes the new *found.
// The search follows faces where the new point's signed distance exceeds the current lower bound.
// low and high bound the distance threshold that separates those faces from the faces that stay.
// If low reaches or exceeds high, the interval is empty and the search ends with result 2.
// It returns the faces being replaced to the free list even then.
// The last edge found starts the fan of new triangles.
// @retail 0x30a880
int c_physlib_penetration_hull::physlib_hull_collect_horizon_edges(int *count, s_physlib_hull_half_edge const **found, s_physlib_penetration_hull_face *face, __m128 const *point)
{
	int result = _physlib_hull_result_ok;
	for (int i = 0; i < k_physlib_hull_face_edge_count; i++)
	{
		s_physlib_hull_half_edge const *twin = face->edges[i].twin;
		s_physlib_penetration_hull_face *next = twin->face;
		if (next->mark == _physlib_hull_face_mark_unvisited)
		{
			// The clipping plane uses the face normal and takes its origin from the first vertex.
			char const mark = (char)((c_physlib_hull_clipping_plane const *)next)->physlib_hull_clip_projection_interval(point, &low, &high);
			next->mark = mark;
			if (mark == _physlib_hull_face_mark_above_low)
			{
				result = physlib_hull_collect_horizon_edges(count, found, next, point);
				if (result == _physlib_hull_result_failed)
				{
					break;
				}
			}
			else if (mark == _physlib_hull_face_mark_empty_interval)
			{
				result = _physlib_hull_result_failed;
				break;
			}
		}
		// A surviving face can contribute several edges. Record each twin even on a repeat visit.
		if (next->mark == _physlib_hull_face_mark_not_above_low)
		{
			((s_physlib_hull_fan_vertex *)twin->vertex)->horizon_edge = (s_physlib_hull_half_edge *)twin;
			(*count)++;
			*found = twin;
		}
	}
	// Even on failure, return this face to the free list. The largest distance keeps it
	// out of the nearest-face search while its slot awaits reuse.
	face->distance = k_physlib_hull_max_distance;
	free_records[free_count] = face;
	free_count++;
	return result;
}
