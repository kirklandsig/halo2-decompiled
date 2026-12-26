#ifndef RENDER_GEOMETRY_H
#define RENDER_GEOMETRY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

// The decal cache and the map loader both build vertex buffer headers.
enum
{
	k_vertex_buffer_one_reference = 1,
	k_vertex_buffer_physical_address_mask = 0x0fffffff
};

struct s_stream_description
{
	byte format;  /* e_vertex_layout */
	byte stride;
	word vertex_count;
	/* Where the vertices begin in data, for the processor, and in the buffer, for the graphics device */
	long data_offset;
	long offset;
	byte *data;
	long buffer;
};
CHECK_SIZE(s_stream_description, 0x14);
CHECK_OFFSET(s_stream_description, format, 0);
CHECK_OFFSET(s_stream_description, stride, 1);
CHECK_OFFSET(s_stream_description, data_offset, 4);
CHECK_OFFSET(s_stream_description, offset, 8);
CHECK_OFFSET(s_stream_description, data, 0xc);
CHECK_OFFSET(s_stream_description, buffer, 0x10);

/* A stream of vertices of a geometry. Its description is all that the renderer reads. */
struct s_geometry_stream
{
	s_stream_description description;
	byte unknown14[0xc];
};
CHECK_SIZE(s_geometry_stream, 0x20);

/* A run of indices that is drawn only if it can be seen. A bound_index of k_no_subpart_bound means that
   nothing bounds it, so it always counts as seen. */
struct s_draw_subpart
{
	word first, count;
	word bound_index;
	word unknown06;
};
CHECK_SIZE(s_draw_subpart, 8);
enum { k_no_subpart_bound = 0xffff };

/* The sphere around a subpart, in the space of the node that it follows */
struct s_visibility_bound_record
{
	point3f center;
	real radius;
	byte transform_index;
	byte unknown11[3];
};
CHECK_SIZE(s_visibility_bound_record, 0x14);

struct s_geometry_part_range;

/* The geometry of a section: its parts, each with a material, the subparts of those, and the vertices. For the
   search for visible subparts it has a tree or, without one, a sphere for each subpart. */
struct s_draw_geometry
{
	long part_count;
	s_geometry_part_range *parts;
	long subpart_count;
	s_draw_subpart *subparts;
	long bound_count;
	s_visibility_bound_record *bounds;
	byte unknown18[8];
	long index_count;
	word *indices;
	byte unknown28[4];
	byte *visibility_tree;
	/* The numbers in the leaves of the tree: the subparts, then for each subpart its place in the first
	   list, then the parts and for each part its place in that list */
	long tree_index_count;
	word *tree_indices;
	long stream_count;
	s_geometry_stream const *streams;
};
CHECK_SIZE(s_draw_geometry, 0x40);
CHECK_OFFSET(s_draw_geometry, parts, 4);
CHECK_OFFSET(s_draw_geometry, subpart_count, 8);
CHECK_OFFSET(s_draw_geometry, subparts, 0xc);
CHECK_OFFSET(s_draw_geometry, bounds, 0x14);
CHECK_OFFSET(s_draw_geometry, index_count, 0x20);
CHECK_OFFSET(s_draw_geometry, indices, 0x24);
CHECK_OFFSET(s_draw_geometry, visibility_tree, 0x2c);
CHECK_OFFSET(s_draw_geometry, tree_indices, 0x34);
CHECK_OFFSET(s_draw_geometry, stream_count, 0x38);
CHECK_OFFSET(s_draw_geometry, streams, 0x3c);

/* The geometry of a section of a render model. Its vertices name their nodes by the places in nodes, a list of nodes of
   the model, or if that is empty by the nodes themselves. */
struct s_render_model_section_geometry
{
	s_draw_geometry geometry;
	byte unknown40[0x64 - 0x40];
	long node_count;
	byte *nodes;
};
CHECK_OFFSET(s_render_model_section_geometry, node_count, 0x64);
CHECK_OFFSET(s_render_model_section_geometry, nodes, 0x68);

#endif
