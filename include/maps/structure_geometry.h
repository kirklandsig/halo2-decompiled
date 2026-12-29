/* The records of a level's geometry, both the triangles to draw and the surfaces to collide with.
   Start at s_level_cluster for a region of the level, connected to its neighbors by portals, at s_bsp3d for
   the collision BSP (a tree of planes that divides space into leaves), and at s_structure_instance_definition
   for repeating geometry placed by each s_structure_geometry_instance. s_structure_bsp_tag in globals.h holds
   the level's arrays of these records. Smaller records hold the level's fog planes and weather and the directions in
   which its textures scroll.
   Render models use the same summary and cache block for their sections.
   The collision BSP links surface hits to triangles in the visible geometry. */

#ifndef STRUCTURE_GEOMETRY_H
#define STRUCTURE_GEOMETRY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "geometry_cache.h"

enum
{
	k_structure_axis_count = 3,
	k_structure_bound_count = 2,
	k_bsp3d_child_storage_size = 6, /* bytes of a node's two children, 24 bits each */
	k_structure_instance_limit = 1024,
	k_cluster_has_doors_flag = 2 /* Visibility from this cluster depends on doors. */
};

/* A portal can block the view from either side. For portals with doors, g_machine_portal_open_bits
   tracks which doors are open. */
enum
{
	k_portal_blocks_view_from_behind_flag = 1 << 1,
	k_portal_has_door_flag = 1 << 2,
	k_portal_starts_closed_flag = 1 << 3,
	k_portal_blocks_view_from_front_flag = 1 << 4
};

/* The bits of a node's child in the collision BSP and of the plane index that a collision reports */
enum
{
	k_bsp3d_child_is_leaf_flag = 0x800000,
	k_bsp3d_leaf_index_mask = 0x7fffff,

	/* The high bit selects the opposite side of the plane. */
	k_bsp3d_plane_is_reversed_flag = 0x8000,
	k_bsp3d_plane_index_mask = 0x7fff,
};

struct s_bsp_shape_storage;
struct s_draw_geometry;
struct s_predicted_resource;

/* What the renderer has to know about a section, a piece of geometry that loads as one, before it draws it.
   It selects the vertex program and skips empty sections. */
struct s_geometry_part_summary
{
	/* What the section holds. render_model_draw_with_nodes skips a section if one of the three is zero. */
	word vertex_count;
	word triangle_count;  /* without those that repeat a corner, which only join the strips of a model */
	word part_count;
	byte unknown06[0xa];
	/* The variant of the vertex program for the parts that take their light from the lightmap, types 1 to 3 of
	   e_geometry_part_type (geometry_materials.h), and for the parts without a lightmap, types 4 and 5. */
	signed char lightmapped_program;
	signed char no_lightmap_program;
	byte unknown12[2];
	/* How the vertices follow the model's nodes. Kinds 0 and 1 count as rigid, and with 1 all vertices follow one node.
	   Kinds 2 and 3 count as skinned, which lets a vertex follow several nodes. vertex_shader_get_variant chooses the
	   vertex program for each kind. */
	word vertex_kind;
	word compression_flags;  /* as vertex_compression_set_constants takes them */
	byte unknown18[8];
	/* A node map is a section's own list of the model nodes that move it. */
	byte node_count;      /* Without a node map, use this many model nodes. Zero takes up to the first 40. */
	byte own_node_count;  /* Number of matrices to reserve for the section's node map. */
	byte unknown22[2];
	/* Subparts are runs of indices within a material part that visibility tests select (s_draw_geometry in
	   render_geometry.h). */
	word subpart_count;
	byte unknown26[2];
};
CHECK_SIZE(s_geometry_part_summary, 0x28);
CHECK_OFFSET(s_geometry_part_summary, lightmapped_program, 0x10);
CHECK_OFFSET(s_geometry_part_summary, vertex_kind, 0x14);
CHECK_OFFSET(s_geometry_part_summary, compression_flags, 0x16);
CHECK_OFFSET(s_geometry_part_summary, node_count, 0x20);
CHECK_OFFSET(s_geometry_part_summary, subpart_count, 0x24);

/* A section of a render model: its summary, the node that moves it and the block that the geometry cache loads. */
struct s_model_section_record
{
	byte unknown00[4];
	s_geometry_part_summary info;
	short node_index;  /* NONE uses the region's range of node matrices when drawing the section. */
	byte unknown2e[6];
	s_draw_geometry *geometry;  /* the first part of an s_render_model_section_geometry */
	s_geometry_block_info block;
};
CHECK_SIZE(s_model_section_record, 0x5c);
CHECK_OFFSET(s_model_section_record, node_index, 0x2c);
CHECK_OFFSET(s_model_section_record, geometry, 0x34);
CHECK_OFFSET(s_model_section_record, block, 0x38);

/* Clusters and instance definitions both begin with this cached section. */
struct s_structure_section
{
	s_geometry_part_summary info;
	s_geometry_block_info block;
	byte unknown4c[4];
	s_draw_geometry *geometry;
};
CHECK_SIZE(s_structure_section, 0x54);
CHECK_OFFSET(s_structure_section, block, 0x28);
CHECK_OFFSET(s_structure_section, geometry, 0x50);

/* A cluster or another tag lists resources to request ahead of time. */
struct s_predicted_resource_block
{
	long count;
	s_predicted_resource *resources;
};

/* A cluster is a region of the level connected to its neighbors by portals. The renderer tests its
   geometry and its placed instances separately. An instance can belong to several clusters. */
struct s_level_cluster
{
	s_structure_section section;
	real bounds[k_structure_axis_count][k_structure_bound_count];  /* the lowest and the highest x, y and z */
	char fog_sky_index;  /* NONE lets the visible sky supply fog. */
	byte unknown6d;
	char sky_index;  /* in the scenario, or NONE */
	signed char fog_entry_index;  /* in the scenario, or NONE */
	/* The plane fog, or NONE. fog_reference is a planar fog of the scenario that fills the whole cluster or, with
	   k_fog_reference_plane_flag (structure_location.h), a fog plane of the structure, behind which the fog lies.
	   fog_plane_index is the fog plane that a view from the cluster uses. */
	char fog_reference;
	char fog_plane_index;
	short sound_index;  /* its ambient sound, or NONE */
	short environment_index;  /* its sound environment, or NONE */
	short weather_index;  /* its s_weather_palette_entry, or NONE */
	short sound_path_index;  /* the portals that lead to clusters with another ambient sound */
	short environment_path_index;  /* the portals that lead to clusters with another sound environment */
	short first_decal;  /* or NONE */
	word decal_count;
	dword flags;  /* k_cluster_has_doors_flag */
	s_predicted_resource_block expected_resources;
	long portal_count;
	short *portal_indices;
	byte unknown94[0x98 - 0x94];
	long instance_count;
	word *instance_indices;
	byte unknowna0[0xa8 - 0xa0];
	/* The search tree of the instances, which c_physlib_tree_shape walks to find those that a line may hit: its size in
	   bytes and its address. With a size of zero, the search along a line skips the instances of this cluster. */
	long instance_tree_code_size;
	long instance_tree_code;
};
CHECK_SIZE(s_level_cluster, 0xb0);
CHECK_OFFSET(s_level_cluster, fog_sky_index, 0x6c);
CHECK_OFFSET(s_level_cluster, sky_index, 0x6e);
CHECK_OFFSET(s_level_cluster, weather_index, 0x76);
CHECK_OFFSET(s_level_cluster, flags, 0x80);
CHECK_OFFSET(s_level_cluster, expected_resources, 0x84);
CHECK_OFFSET(s_level_cluster, portal_count, 0x8c);
CHECK_OFFSET(s_level_cluster, instance_count, 0x98);
CHECK_OFFSET(s_level_cluster, instance_indices, 0x9c);
CHECK_OFFSET(s_level_cluster, instance_tree_code_size, 0xa8);
CHECK_OFFSET(s_level_cluster, instance_tree_code, 0xac);

/* A plane of the level with a fog behind it. planar_fog_index is a planar fog of the scenario. material_type is what a
   collision with the plane reports, or NONE for a plane that nothing hits. */
struct s_bsp_fog_plane
{
	short planar_fog_index;
	short material_type;
	plane3f plane;
	byte unknown14[4];
};
CHECK_SIZE(s_bsp_fog_plane, 0x18);
CHECK_OFFSET(s_bsp_fog_plane, plane, 4);

/* The weather of a part of the level. The two tags are what falls and the wind, either of them NONE. */
struct s_weather_palette_entry
{
	byte unknown00[0x24];
	long weather_tag_index;
	byte unknown28[0x50 - 0x28];
	long wind_tag_index;
	vector3f wind_direction;
	real wind_scale;
	byte unknown64[0x88 - 0x64];
};
CHECK_SIZE(s_weather_palette_entry, 0x88);
CHECK_OFFSET(s_weather_palette_entry, wind_tag_index, 0x50);

/* A flat polygon between two clusters, the one behind its plane and the one in front of it. center and radius are its
   bounding sphere. */
struct s_structure_portal
{
	short back_cluster_index;
	short front_cluster_index;
	long plane_index;
	point3f center;
	real radius;
	long flags;
	long vertex_count;
	point3f *vertices;
};
CHECK_SIZE(s_structure_portal, 0x24);
CHECK_OFFSET(s_structure_portal, flags, 0x18);

/* One division of space in a BSP, the tree that finds the leaf around a point. A plane splits the space of the
   node in two. The node stores two signed 24-bit children, back then front. A child can name another node,
   a leaf or the space outside the level (all bits set). */
struct s_bsp3d_node
{
	short plane;
	byte children[k_bsp3d_child_storage_size];
};
CHECK_SIZE(s_bsp3d_node, 8);

/* A plane that a node of the BSP splits space with. Points with normal dot position equal to distance
   count as in front of it. */
struct s_bsp3d_plane
{
	vector3f normal;
	real distance;
};

/* A surface of the collision BSP with its plane, its boundary and its material. The instance filter tests the
   flags in a full dword. Prism construction reads the fields separately.
   s_bsp_collision_surface in collision_bsp_queries.h reads the plane and edge indices unsigned. */
struct s_collision_bsp_surface_view
{
	short plane_index;
	short first_edge_index;
	union
	{
		dword flags_and_material;
		struct
		{
			byte flags;
			byte breakable_index;
			short material_index;
		};
	};
};
CHECK_SIZE(s_collision_bsp_surface_view, 8);
CHECK_OFFSET(s_collision_bsp_surface_view, flags_and_material, 4);

/* A collision BSP, which tells where a point lies and what a line hits. The level has one and so does each
   instance definition. */
struct s_bsp3d
{
	long node_count;
	s_bsp3d_node *nodes;
	long plane_count;
	s_bsp3d_plane *planes;
	long leaf_count;
	byte leaf_and_projection_data[0x28 - 0x14]; // Collision leaves, plane references and the 2D tree.
	long surface_count;
	s_collision_bsp_surface_view *surfaces;
	byte edge_and_vertex_data[0x40 - 0x30]; // Counts and pointers used to walk surface boundaries.
};
CHECK_SIZE(s_bsp3d, 0x40);
CHECK_OFFSET(s_bsp3d, surface_count, 0x28);
CHECK_OFFSET(s_bsp3d, surfaces, 0x2c);

/* A BSP leaf names its cluster and a run of triangle references in the visible geometry. */
struct s_structure_leaf
{
	short cluster_index;
	short triangle_count;
	long first_triangle;
};
CHECK_SIZE(s_structure_leaf, 8);

/* The leaf links a visible triangle to the BSP plane it lies on. */
struct s_structure_triangle_reference
{
	word first_index; // Offset of the first corner in the section index buffer.
	word triangle_index;
	long node_index; // NONE if no BSP node supplies the plane.
};
CHECK_SIZE(s_structure_triangle_reference, 8);

/* The directions on a surface in which its texture coordinates U and V scroll.
   A collision material selects its pair with scroll_axes_index. */
struct s_surface_scroll_axes
{
	vector3f u;
	vector3f v;
};

/* A piece of geometry that the level can place many times. The placements share its section to draw, its collision BSP
   and the references from that BSP to the visible triangles. */
struct s_structure_instance_definition
{
	s_structure_section section;
	byte unknown54[0x70 - 0x54];
	s_bsp3d bsp;
	byte unknownb0[4];
	s_bsp_shape_storage *shape_storage;  /* collision_bsp_construct_shapes (level_collision_shape.h) builds the physics shapes there. */
	long leaf_count;
	s_structure_leaf *leaves;
	byte unknownc0[4];
	s_structure_triangle_reference *triangle_references;
};
CHECK_SIZE(s_structure_instance_definition, 0xc8);
CHECK_OFFSET(s_structure_instance_definition, bsp, 0x70);
CHECK_OFFSET(s_structure_instance_definition, shape_storage, 0xb4);
CHECK_OFFSET(s_structure_instance_definition, leaves, 0xbc);
CHECK_OFFSET(s_structure_instance_definition, triangle_references, 0xc4);

/* A placement in the level supplies the transform and world bounding sphere for a shared definition. */
struct s_structure_geometry_instance
{
	transform4x3f transform;
	short definition_index;
	byte unknown36[6];
	point3f center;
	real radius;
	byte unknown4c[0x56 - 0x4c];
	short uses_vertex_lightmap; // Nonzero selects baked vertex colors.
};
CHECK_SIZE(s_structure_geometry_instance, 0x58);
CHECK_OFFSET(s_structure_geometry_instance, definition_index, 0x34);
CHECK_OFFSET(s_structure_geometry_instance, uses_vertex_lightmap, 0x56);

#endif
