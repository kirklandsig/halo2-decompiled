/* The parts of the structure bsp, the tag that holds a part of the level (s_structure_bsp_tag): its clusters,
   the portals between them, and the instanced pieces and their definitions. Also the sections of a render model,
   whose geometry is described in the same way. */

#ifndef STRUCTURE_GEOMETRY_H
#define STRUCTURE_GEOMETRY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "geometry_cache.h"

struct s_draw_geometry;

/* What each of these holds about its geometry besides the geometry itself */
struct s_geometry_part_summary
{
	word counts[3];  /* a section with a count of 0 has nothing to draw */
	byte unknown06[0xa];
	/* The vertex programs, in the variants of vertex_shader_get_variant, for parts of types 1 to 3 and for
	   those of types 4 and 5 */
	signed char lightmapped_program;
	signed char no_lightmap_program;
	byte unknown12[2];
	word vertex_kind;
	word compression_flags;  /* as vertex_compression_set_constants takes them */
	byte unknown18[8];
	/* In a render model: how many nodes its vertices name, or 0 for the first nodes of the model, and how many nodes it
	   lists itself */
	byte node_count;
	byte own_node_count;
	byte unknown22[2];
	word subpart_count;
	byte unknown26[2];
};
CHECK_SIZE(s_geometry_part_summary, 0x28);
CHECK_OFFSET(s_geometry_part_summary, lightmapped_program, 0x10);
CHECK_OFFSET(s_geometry_part_summary, vertex_kind, 0x14);
CHECK_OFFSET(s_geometry_part_summary, compression_flags, 0x16);
CHECK_OFFSET(s_geometry_part_summary, node_count, 0x20);
CHECK_OFFSET(s_geometry_part_summary, subpart_count, 0x24);

/* A section of a render model */
struct s_model_section_record
{
	byte unknown00[4];
	s_geometry_part_summary info;
	short node_index;
	byte unknown2e[6];
	s_draw_geometry *geometry;  /* the first part of an s_render_model_section_geometry */
	s_geometry_block_info block;
};
CHECK_SIZE(s_model_section_record, 0x5c);
CHECK_OFFSET(s_model_section_record, node_index, 0x2c);
CHECK_OFFSET(s_model_section_record, geometry, 0x34);
CHECK_OFFSET(s_model_section_record, block, 0x38);

/* What a cluster and the definition of an instanced piece begin with */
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

struct s_predicted_resource;

/* What to load for something, in the order of use */
struct s_predicted_resource_block
{
	long count;
	s_predicted_resource *resources;
};

enum { k_cluster_has_doors_flag = 2 };  /* what is seen from it depends on doors */

/* A cluster is a space of the level that is drawn, or left out, as a whole. It lists the portals that lead out
   of it by their indices. */
struct s_level_cluster
{
	s_structure_section section;
	real bounds[3][2];  /* the lowest and the highest x, y and z */
	byte unknown6c[2];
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
	s_predicted_resource_block predicted_resources;
	long portal_count;
	short *portal_indices;
	byte unknown94[0x98 - 0x94];
	long instance_count;
	word *instance_indices;
	byte unknowna0[0xa8 - 0xa0];
	long instance_tree_count;  /* a positive count enables the ray query */
	long instance_tree_code;  /* passed to c_havok_tree_shape */
};
CHECK_SIZE(s_level_cluster, 0xb0);
CHECK_OFFSET(s_level_cluster, sky_index, 0x6e);
CHECK_OFFSET(s_level_cluster, weather_index, 0x76);
CHECK_OFFSET(s_level_cluster, flags, 0x80);
CHECK_OFFSET(s_level_cluster, predicted_resources, 0x84);
CHECK_OFFSET(s_level_cluster, portal_count, 0x8c);
CHECK_OFFSET(s_level_cluster, instance_count, 0x98);
CHECK_OFFSET(s_level_cluster, instance_indices, 0x9c);
CHECK_OFFSET(s_level_cluster, instance_tree_count, 0xa8);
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

/* s_structure_portal.flags. Nothing is seen through a portal from a side that blocks the view. A door or other machine
   opens and closes one with a door (g_machine_portal_open_bits). */
enum
{
	k_portal_blocks_view_from_behind_flag = 1 << 1,
	k_portal_has_door_flag = 1 << 2,
	k_portal_blocks_view_from_front_flag = 1 << 4
};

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

/* A bsp of space. A node holds the index of its plane and two children of 24 bits, first the one behind the
   plane, then the one in front of it. */
enum
{
	k_bsp3d_child_is_leaf_flag = 0x800000,
	k_bsp3d_leaf_index_mask = 0x7fffff,

	/* in the number of a plane, where it is given with the side that faces the viewer */
	k_bsp3d_plane_is_reversed_flag = 0x8000,
	k_bsp3d_plane_index_mask = 0x7fff,
};

struct s_bsp3d_node
{
	short plane;
	byte children[6];
};
CHECK_SIZE(s_bsp3d_node, 8);

struct s_bsp3d_plane
{
	vector3f normal;
	real distance;
};

// The instance filter tests the flags in a full dword. Prism construction reads the fields separately.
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

struct s_bsp3d
{
	long node_count;
	s_bsp3d_node *nodes;
	long plane_count;
	s_bsp3d_plane *planes;
	long leaf_count;
	byte unknown14[0x28 - 0x14];
	long surface_count;
	s_collision_bsp_surface_view *surfaces;
	byte unknown30[0x40 - 0x30];
};
CHECK_SIZE(s_bsp3d, 0x40);
CHECK_OFFSET(s_bsp3d, surface_count, 0x28);
CHECK_OFFSET(s_bsp3d, surfaces, 0x2c);

/* A leaf of the bsp, the smallest cell of space, with the triangles of the visible geometry that lie at it: a run in the
   list of triangle references */
struct s_structure_leaf
{
	short cluster_index;
	short triangle_count;
	long first_triangle;
};
CHECK_SIZE(s_structure_leaf, 8);

/* A triangle of the visible geometry: the place of its first corner among the indices of its section, its number, and
   the node of the bsp whose plane it lies in */
struct s_structure_triangle_reference
{
	word first_index;
	word triangle_index;
	long node_index;
};
CHECK_SIZE(s_structure_triangle_reference, 8);

/* The directions on a surface along which its shader scrolls the first and the second texture coordinate */
struct s_surface_scroll_axes
{
	vector3f first;
	vector3f second;
};

/* The most instances of geometry that a part of the level has */
enum { k_structure_instance_limit = 1024 };

/* A piece of level geometry that the level uses in several places */
struct s_structure_instance_definition
{
	s_structure_section section;
	byte unknown54[0x70 - 0x54];
	s_bsp3d bsp;
	byte unknownb0[4];
	long shape_storage;  /* collision_bsp_construct_shapes builds the shapes here */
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

struct s_structure_geometry_instance
{
	transform4x3f transform;
	short definition_index;
	byte unknown36[6];
	point3f center;
	real radius;
	byte unknown4c[0x56 - 0x4c];
	short uses_vertex_lightmap;
};
CHECK_SIZE(s_structure_geometry_instance, 0x58);
CHECK_OFFSET(s_structure_geometry_instance, definition_index, 0x34);
CHECK_OFFSET(s_structure_geometry_instance, uses_vertex_lightmap, 0x56);

#endif
