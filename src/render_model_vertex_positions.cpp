// @flags /O2 /arch:SSE /Gr
/* Reads the position of a vertex of a render model and the node that it moves with, from the plain and from the
   packed vertex formats. structures.cpp uses it to find the triangle at a point of collision. */

#include "base_definitions.h"
#include "globals.h"
#include "vertex_inputs.h"
#include "render_geometry.h"
#include "render_model_vertex_positions.h"

#define k_packed_position_half_step 0.000007629511f

struct s_vertex_position_bounds
{
	real x0, x1, y0, y1, z0, z1;
};

struct s_vertex_position_node
{
	point3f position;
	byte node;
	byte unknown0d[3];
};

struct s_packed_vertex_position
{
	short x, y, z;
};

struct s_packed_vertex_position_node
{
	short x, y, z;
	byte node;
	byte unknown07;
};

CHECK_SIZE(s_vertex_position_node, 0x10);
CHECK_SIZE(s_packed_vertex_position, 6);
CHECK_SIZE(s_packed_vertex_position_node, 8);

// Turns three packed coordinates into a position. A packed value counts steps of 1/65535 of the range, so -32768
// gives the lower bound and 32767 the upper. k_packed_position_half_step is half of such a step.
PRIVATE __forceinline void render_model_expand_vertex_coordinates(short packed_x, short packed_y, short packed_z,
	s_vertex_position_bounds const *bounds, vector3f const *range, point3f *point)
{
	point3f result;
	result.x = (((real)packed_x * 2.0f + 1.0f) * k_packed_position_half_step + 0.5f) * range->i + bounds->x0;
	result.y = (((real)packed_y * 2.0f + 1.0f) * k_packed_position_half_step + 0.5f) * range->j + bounds->y0;
	result.z = (((real)packed_z * 2.0f + 1.0f) * k_packed_position_half_step + 0.5f) * range->k + bounds->z0;
	*point = result;
}

// Expands a packed position using the span of each axis in the model bounds.
PRIVATE __forceinline void render_model_decode_vertex_position(short packed_x, short packed_y, short packed_z,
	s_vertex_position_bounds const *bounds, point3f *point)
{
	vector3f range = { bounds->x1 - bounds->x0, bounds->y1 - bounds->y0, bounds->z1 - bounds->z0 };
	render_model_expand_vertex_coordinates(packed_x, packed_y, packed_z, bounds, &range, point);
}

/* Reads the position of a vertex and, if node is given, the number of its node, 0 where the format has none.
   In a section with a node list the number is an index into that list, not into the nodes of the model.
   Only the packed formats use the bounds. An unknown format gives the origin. */
// @retail 0x23ac30
void render_model_read_vertex_position(s_draw_geometry const *source, long index,
	s_vertex_position_bounds const *bounds, point3f *point, long *node)
{
	// The first stream holds positions. The processor reads them here, yet the cases below add offset, the place
	// in the graphics buffer, to data and not data_offset.
	s_stream_description const *buffer = &source->streams->description;
	// The format gives the layout of the bytes at that offset, including any node index.
	switch (buffer->format)
	{
	case _vertex_layout_position:
		{
			point3f const *vertices = (point3f const *)(buffer->data + buffer->offset);
			*point = vertices[index];
			if (node)
				*node = 0;
		}
		break;
	case _vertex_layout_packed_position:
		{
			s_packed_vertex_position const *vertices = (s_packed_vertex_position const *)(buffer->data + buffer->offset);
			render_model_decode_vertex_position(vertices[index].x, vertices[index].y, vertices[index].z, bounds, point);
			if (node)
				*node = 0;
		}
		break;
	case _vertex_layout_position_and_node:
		{
			s_vertex_position_node const *vertices = (s_vertex_position_node const *)(buffer->data + buffer->offset);
			*point = vertices[index].position;
			if (node)
				*node = vertices[index].node;
		}
		break;
	case _vertex_layout_packed_position_and_node:
		{
			s_packed_vertex_position_node const *vertices =
				(s_packed_vertex_position_node const *)(buffer->data + buffer->offset);
			render_model_decode_vertex_position(vertices[index].x, vertices[index].y, vertices[index].z, bounds, point);
			if (node)
				*node = vertices[index].node;
		}
		break;
	default:
		*point = *g_real_math_origin3d;
		if (node)
			*node = 0;
		break;
	}
}
