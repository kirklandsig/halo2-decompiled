/* The mesh of a model or level section starts with s_draw_geometry. See s_model_section_record
   and s_structure_section in structure_geometry.h for the cache block that supplies it.
   fixup_group_apply in geometry_fixups.cpp fills in the pointers after the block arrives.
   Visibility tests select the subparts of each material to draw. */

#ifndef RENDER_GEOMETRY_H
#define RENDER_GEOMETRY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "geometry_fixups.h"
#include "real_math_types.h"

/* The decal and geometry caches build vertex buffer headers with one reference and the low 28 bits
   of the physical address. */
enum
{
	k_vertex_buffer_one_reference = 1,
	k_vertex_buffer_physical_address_mask = 0x0fffffff
};

enum { k_no_subpart_bound = 0xffff };

/* The loader gives the processor and graphics device separate addresses for the same stream. */
struct s_stream_description
{
	byte format;  /* e_vertex_layout */
	byte stride; /* Bytes per vertex. */
	word vertex_count;  /* The loader writes a signed short through s_fixup_stream. */
	long data_offset; /* Bytes from data to the first vertex. */
	long offset; /* Bytes to the first vertex in the graphics buffer. */
	byte *data;
	long buffer; /* Address of the device resource header. */
};
CHECK_SIZE(s_stream_description, 0x14);
CHECK_OFFSET(s_stream_description, format, 0);
CHECK_OFFSET(s_stream_description, stride, 1);
CHECK_OFFSET(s_stream_description, data_offset, 4);
CHECK_OFFSET(s_stream_description, offset, 8);
CHECK_OFFSET(s_stream_description, data, 0xc);
CHECK_OFFSET(s_stream_description, buffer, 0x10);

/* The geometry cache builds a resource header immediately after the stream description. */
struct s_geometry_stream
{
	s_stream_description description;
	s_fixup_trailer inline_trailer;
};
CHECK_SIZE(s_geometry_stream, 0x20);

/* A run of indices within a part. Without a tree, the sphere test accepts k_no_subpart_bound
   without a test. The frustum test requires a valid bound index. */
struct s_draw_subpart
{
	word first; /* Start in the section index array. */
	word count;
	word bound_index;
	word unknown06;
};
CHECK_SIZE(s_draw_subpart, 8);

/* The sphere is in the model's default pose. The frustum test moves its center with the node
   and keeps its radius. The sphere test moves the query point back into the default pose. */
struct s_visibility_bound_record
{
	point3f center;
	real radius;
	byte transform_index; /* The model node that the sphere moves with. */
	byte unknown11[3];
};
CHECK_SIZE(s_visibility_bound_record, 0x14);

struct s_geometry_part_range; /* Material and index range in geometry_materials.h. */

/* Each section groups its indices into parts by material. A part holds runs of indices called
   subparts. The renderer finds visible subparts with a tree or, when the tree is absent, a sphere
   test. The indices select vertices in the streams. */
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
	/* Subpart indices in tree order, then each subpart's position in that list.
	   A second tree, when present, has the same two lists for whole parts. */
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

/* A render model section's vertices index its node list. Each entry gives a model node index.
   With an empty list the vertices use the model's indices directly. */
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
