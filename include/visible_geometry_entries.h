/* The renderer records visible model sections, clusters and geometry instances for a view.
   First-person geometry has a separate list of indices and a copy of the entries for each light. */

#ifndef VISIBLE_GEOMETRY_ENTRIES_H
#define VISIBLE_GEOMETRY_ENTRIES_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The low 21 bits of render_flags. visibility_get_geometry_flags, visibility_submit_instances and
   object_render_request_submit set them. */
enum
{
	_visible_entry_is_marked_bit = 0,  /* at least one part can be seen or reached */
	_visible_entry_is_lit_bit = 1,
	_visible_entry_casts_shadow_bit = 2,
	_visible_entry_has_cluster_mask_bit = 3,  /* Part tests use a cluster mask index instead of a cluster position. */
	/* The sides of the plane that splits the view into depth layers, both for one that it cuts */
	_visible_entry_is_behind_plane_bit = 4,
	_visible_entry_is_in_front_of_plane_bit = 5,
	_visible_entry_tests_parts_bit = 6,
	/* Both fog bits can be set when the view draws planar fog without separate layers. */
	_visible_entry_is_in_planar_fog_bit = 7,
	_visible_entry_is_outside_planar_fog_bit = 8,  /* as is the viewer */
	_visible_entry_has_strips_bit = 9,
	_visible_entry_is_first_person_bit = 10,
	_visible_entry_is_first_person_foreground_bit = 11,
	_visible_entry_is_instance_bit = 12,  /* of level geometry */
	_visible_entry_has_light_transfer_bit = 13,
	_visible_entry_is_in_sky_bit = 14,
	_visible_entry_overrides_material_bit = 15,
	k_visible_entry_flags_mask = 0x1fffff,
	k_visible_entry_matrix_count_mask = 0xff,
	k_visible_entry_matrix_count_shift = 21,  /* eight bits above the flags */
	k_visible_entry_lightmap_kind_shift = 29,  /* e_lightmap_kind, in the top three bits */
};
#define k_visible_entry_lightmap_kind_mask 0xe0000000
#define VISIBLE_ENTRY_FLAG(bit) (1 << (bit))

/* The packed numbers in flags: the region of the model, the depth group, the section of the model or the
   cluster, the instance of level geometry or the lightmap of a scenery object, and how the vertices follow
   the nodes. */
enum
{
	k_visible_entry_region_bits = 4,
	k_visible_entry_depth_group_bits = 5,
	k_visible_entry_section_bits = 9,
	k_visible_entry_region_mask = 0xf,
	k_visible_entry_group_index_mask = 0x1f,
	k_visible_entry_section_mask = 0x1ff,
	k_visible_entry_instance_mask = 0x7ff,
	k_visible_entry_section_shift = 9,
	k_visible_entry_instance_shift = 18,
	k_visible_entry_vertex_kind_shift = 29,
	k_visible_entry_lower_bits_mask = 0x1fffffff,
};
#define VISIBLE_ENTRY_REGION(flags) ((flags) & k_visible_entry_region_mask)
#define VISIBLE_ENTRY_DEPTH_GROUP(flags) (((flags) >> k_visible_entry_region_bits) & k_visible_entry_group_index_mask)
#define VISIBLE_ENTRY_SECTION(flags) (((flags) >> k_visible_entry_section_shift) & k_visible_entry_section_mask)
#define VISIBLE_ENTRY_INSTANCE(flags) (((flags) >> k_visible_entry_instance_shift) & k_visible_entry_instance_mask)
#define VISIBLE_ENTRY_VERTEX_KIND(flags) ((flags) >> k_visible_entry_vertex_kind_shift)
/* The vertex kind in its place, and the kind whose vertices all follow the one node of their section */
#define k_visible_entry_vertex_kind_mask 0xe0000000
#define k_visible_entry_follows_one_node 0x20000000
enum
{
	k_no_depth_group = k_visible_entry_group_index_mask,
	k_no_visible_instance = k_visible_entry_instance_mask,
	k_visible_entry_depth_group_mask = 0x1f0,
	k_visible_entry_sort_level_mask = 15,
	k_visible_entry_sort_upper_mask = 0xf0,
	k_visible_entry_full_camouflage = 0xff,
};

enum
{
	k_first_person_geometry_limit = 32,
	k_first_person_light_limit = 8,
	k_first_person_light_first_block = 1,
	k_visible_entry_context_bytes = 0x10
};

/* Byte offsets within draw_context. The first four bytes hold a pointer to the shader inputs. */
enum
{
	k_visible_subparts_offset = 4,
	k_visible_clusters_offset = 8,
	k_visible_opacity_offset = 10,
	k_visible_sort_offset = 11,
	k_visible_transform_offset = 12
};

struct transform4x3f;
struct s_shader_input_context;

/* A piece of geometry to draw: a section of a model (tag is its render model), or with a tag of NONE a cluster
   or an instance of the level. */
struct s_visible_geometry_entry
{
	dword render_flags; /* Visibility flags, matrix count and lightmap kind. */
	long tag;
	dword transform_table_handle; /* Locates the model matrices. */
	dword flags; /* Region, depth group, section, instance or lightmap, and vertex kind. */
	byte draw_context[k_visible_entry_context_bytes];
};
CHECK_SIZE(s_visible_geometry_entry, 0x20);
CHECK_OFFSET(s_visible_geometry_entry, draw_context, 0x10);

/* What draw_context holds, in this order: a pointer to the object's shader inputs or NULL, a pointer to a bit for
   each subpart that can be seen or NULL, a short that says in which clusters the entry lies, the opacity, the sort
   level in the low four bits of its byte, and the transform of an instance.
   For an object or an instance the short is an index in the query's cluster masks or NONE. For a cluster it is the
   cluster's own position in the query. Reading them as fields of the struct makes other code than the original's. */
#define VISIBLE_ENTRY_OBJECT(entry) (*(s_shader_input_context **)(entry)->draw_context)
#define VISIBLE_ENTRY_SUBPARTS(entry) (*(dword **)((entry)->draw_context + k_visible_subparts_offset))
#define VISIBLE_ENTRY_CLUSTER_MASK(entry) (*(short *)((entry)->draw_context + k_visible_clusters_offset))
#define VISIBLE_ENTRY_OPACITY(entry) ((entry)->draw_context[k_visible_opacity_offset])
#define VISIBLE_ENTRY_SORT_LEVEL(entry) ((entry)->draw_context[k_visible_sort_offset])
#define VISIBLE_ENTRY_TRANSFORM(entry) (*(transform4x3f const **)((entry)->draw_context + k_visible_transform_offset))

/* Another view of s_render_index_cache_block, starting at its light index. count belongs to the
   geometry before it. values spans the next block's geometry, or starts at the view indices for
   the last light. */
struct s_index_cache
{
	long index; /* Light index or NONE. */
	short count;
	short unknown06;
	long values[k_first_person_geometry_limit * sizeof(s_visible_geometry_entry) / sizeof(long)];
};

/* Geometry retained for one first-person light. The light index and entry count follow the geometry. */
struct s_render_index_cache_block
{
	s_visible_geometry_entry entries[k_first_person_geometry_limit];
	long index; /* Light index or NONE. */
	short count;
	short unknown406;
};

/* The renderer uses blocks 1 through 8. Block 0 overlaps the end of g_placement_visible_cells
   in the original layout. The view indices follow the last light, just before g_decal_color_pending. */
struct s_index_cache_storage
{
	struct
	{
		s_render_index_cache_block blocks[k_first_person_light_first_block + k_first_person_light_limit];
		word indices[k_first_person_geometry_limit]; /* Two per long, initialized to NONE. */
	} records;
};
CHECK_SIZE(s_index_cache_storage, 0x2488);

extern s_index_cache_storage g_first_person_light_cache;

/* Start at the first light index so a step of one record lands on the next light index. */
#define FIRST_PERSON_LIGHT_RECORDS \
	((s_index_cache *)&g_first_person_light_cache.records.blocks[k_first_person_light_first_block].index)

#endif
