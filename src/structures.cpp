// @flags /O2 /arch:SSE /Gr
/* Finds the visible triangle at a collision with the level or an object, and the place of the point in it.
   object_surface_lighting.cpp uses the point to sample the lightmap, the lighting baked into the level.
   The level is divided into regions called clusters. An instance is a placed copy of a piece of geometry.
   lightmap_triangle_from_collision takes a hit that is known already. lightmap_trace_triangle looks for one along
   a line. Both hand a hit on the level to structure_get_lightmap_triangle and one on an object whose render model
   has data for baked light to render_model_get_lightmap_triangle. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "geometry_materials.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "geometry_cache.h"
#include "structures.h"
#include "structure_geometry.h"
#include "render_geometry.h"
#include "render_model_tag.h"
#include "lightmap_object_lookup.h"
#include "collision_result.h"
#include "collision_queries.h"
#include "scenery.h"
#include "object_baked_lighting.h"
#include "vector_basis_and_quaternion.h"
#include "resource_requests.h"
#include "matrix_products.h"
#include "quaternion_and_segment_math.h"
#include "object_queries.h"
#include "render_model_vertex_positions.h"
#include "port_differences.h"

enum { k_triangle_vertex_count = 3 };

bool __stdcall render_model_get_lightmap_triangle(s_collision_test_result const *collision,
	long model_index, s_structure_lightmap_triangle *triangle);

/* The detail level of an object's render model whose triangles take the light */
enum { k_lightmap_detail_level = 4 };

/* How far from the last one the next try of lightmap_trace_triangle starts, as a part of the line */
#define k_lightmap_trace_step 0.02f

/* How many starts lightmap_trace_triangle tries, the first included */
enum { k_lightmap_trace_limit = 3 };

/* Tells whether there is a lightmap for the loaded structure BSP, the part of the level in memory. It must have
   bitmaps and the checksum of the structure. */
static __forceinline bool structure_lightmap_available()
{
	return g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section &&
		g_level_baked_lighting->lighting->bitmap_tag_index != NONE &&
		g_level_baked_lighting->lighting->checksum == g_loaded_level_section->checksum;
}

// Returns true if it finds a visible triangle for the collision. Scenery is eligible only if its
// lightmap policy is _scenery_lightmap_policy_without_entry. Excluded scenery ends the search.
// For an eligible object, search its render model if it has usable lightmap data.
// If it lacks that data, trace one unit straight down for level geometry.
// @retail 0x14b120
bool lightmap_triangle_from_collision(s_collision_test_result const *collision, void *triangle_address)
{
	bool result = false;
	// Both searches pass a byte buffer to the tracer as an s_collision_test_result.
	byte local_collision[sizeof(s_collision_test_result)];
	((s_collision_test_result *)local_collision)->material_type = NONE;
	if (!structure_lightmap_available())
		return false;
	s_structure_lightmap_triangle *triangle = (s_structure_lightmap_triangle *)triangle_address;
	triangle->cluster_index = NONE;
	triangle->instance_index = NONE;
	triangle->object_index = NONE;
	bool search_level_geometry = collision->type == _collision_hit_level || collision->type == _collision_hit_instance;
	long object_index = collision->struck_object_index;
	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		bool excluded = object->object_type == _object_kind_scenery &&
			scenery_get_lightmap_policy(object_index) != _scenery_lightmap_policy_without_entry;
		search_level_geometry = false;
		bool found = !excluded && object_get_lightmap_models(object_index, &triangle->render_model_index,
			&triangle->collision_model_index);
		if (!found)
		{
			if (!(excluded | found))
			{
				search_level_geometry = collision_trace_line(k_collision_level_geometry_skip_surface_bit_1_mask,
					&collision->point, g_real_math_down3d, NONE, NONE, (s_collision_test_result *)local_collision);
				collision = (s_collision_test_result const *)local_collision;
			}
		}
		else
			result = render_model_get_lightmap_triangle(collision, triangle->render_model_index, triangle);
	}
	if (search_level_geometry)
		result = structure_get_lightmap_triangle(collision, triangle);
	return result;
}

/* These are s_level_cluster and s_structure_instance_definition without their nested records.
   In both, block and geometry stand for section.block and section.geometry. In the instance
   definition, bsp_nodes stands for bsp.nodes. This layout gives the code of the original in
   structure_get_lightmap_triangle. */
struct s_flat_cluster
{
	byte unknown00[0x28];
	s_geometry_block_info block;
	byte unknown4c[4];
	s_draw_geometry *geometry;
	byte unknown54[0xb0 - 0x54];
};
CHECK_SIZE(s_flat_cluster, sizeof(s_level_cluster));

struct s_flat_instance_definition
{
	byte unknown00[0x28];
	s_geometry_block_info block;
	byte unknown4c[4];
	s_draw_geometry *geometry;
	byte unknown54[0x74 - 0x54];
	s_bsp3d_node *bsp_nodes;
	byte unknown78[0xb8 - 0x78];
	long leaf_count;
	s_structure_leaf *leaves;
	byte unknownc0[4];
	s_structure_triangle_reference *triangle_references;
};
CHECK_SIZE(s_flat_instance_definition, sizeof(s_structure_instance_definition));

/* Returns true if this or any earlier call in the search reads a vertex, even on another triangle.
   Copies the position from the first stream if the array exists and the index is in range.
   A failed read leaves the point untouched. See below for how the original keeps the result. */
static inline bool structure_section_get_vertex(s_draw_geometry const *section, long index, point3f *point
	PORT_ALSO(bool *any_vertex))
{
	s_geometry_stream const *stream = &section->streams[0];
	point3f const *vertices = (point3f const *)(stream->description.data + stream->description.offset);

	/* The original leaves the result unset on a failure. Its three calls are inlined and share one flag for all
	   triangles, which is only ever set to true. So once a vertex has been read, a later one that cannot be read keeps
	   its point from the triangle before. In the PC version any_vertex is that flag. */
	bool result PORT_ONLY(= *any_vertex);
	if (vertices && index >= 0 && index < stream->description.vertex_count)
	{
		*point = vertices[index];
		result = true;
	}
	PORT_SET(*any_vertex, result);
	return result;
}

// Returns true if it finds a triangle containing the hit point on the level or a placed instance.
// Loads the geometry if needed. Takes the first triangle in the collision's range that lies in the
// plane of the hit and contains the point. Leaves object_index alone.
// @retail 0x14ac60
bool structure_get_lightmap_triangle(s_collision_test_result const *collision, s_structure_lightmap_triangle *triangle)
{
	point3f point = collision->point;
	bool result = false;
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	long leaf_index = collision->bsp_surface_reference[_bsp_link_to_leaf];
	long plane_index = collision->bsp_surface_reference[_bsp_link_to_plane] & k_bsp3d_plane_index_mask;
	s_flat_instance_definition *definition = NULL;
	s_draw_geometry *section = NULL;
	long instance_index = collision->geometry_instance_index;
	s_structure_leaf *leaf;

	// A leaf is a region at the end of a branch of the level's partition tree (BSP).
	// A hit on the level uses the leaf's cluster. An instance has its own tree and geometry.
	if (collision->type == _collision_hit_level)
	{
		leaf = &bsp->leaves[leaf_index];
		s_flat_cluster *cluster = &((s_flat_cluster *)bsp->clusters)[leaf->cluster_index];

		if (geometry_cache_block_acquire(&cluster->block, k_geometry_block_read_and_wait))
		{
			section = &cluster->geometry[0];
		}
	}
	else if (collision->type == _collision_hit_instance)
	{
		s_structure_geometry_instance *instance = &bsp->instances[instance_index];

		definition = &((s_flat_instance_definition *)bsp->instance_definitions)[instance->definition_index];
		if (definition->leaf_count == 0)
		{
			return false;
		}
		leaf = &definition->leaves[leaf_index];
		matrix4x3_unapply_point(&instance->transform, &point, &point);
		if (geometry_cache_block_acquire(&definition->block, k_geometry_block_read_and_wait))
		{
			section = &definition->geometry[0];
		}
	}
	else
	{
		/* An empty statement, written this way to match the original's code. Other hit types leave section null. */
		do {} while (false);
	}

	PORT_ONLY(bool any_vertex = false;)
	PORT_ONLY(point3f vertices[k_triangle_vertex_count] = {};)
	triangle->part_lookup_zero = 0;
	// Each triangle at the leaf that lies in the plane of the hit
	if (section)
	{
		for (long reference_index = leaf->first_triangle;
			reference_index < leaf->first_triangle + leaf->triangle_count; reference_index++)
		{
			s_structure_triangle_reference *reference = instance_index == NONE ?
				&bsp->triangle_references[reference_index] :
				&definition->triangle_references[reference_index];

			if (reference->node_index == NONE)
			{
				continue;
			}

			s_bsp3d_node *node = instance_index == NONE ?
				&bsp->bsp[0].nodes[reference->node_index] :
				&definition->bsp_nodes[reference->node_index];

			if (node->plane != plane_index)
			{
				continue;
			}

			word *indices = &section->indices[reference->first_index];
			long zero_out;
			long part_index;
			long part_offset;
			CONSOLE_ONLY(point3f vertices[k_triangle_vertex_count];)
			bool can_test_triangle = true;

			// Look up the triangle's part, load its vertices and test whether they contain the hit point.
			// The part count and array form the prefix expected by the part lookup.
			geometry_part_list_find_index(reference->first_index, (s_geometry_part_list const *)section, &zero_out, &part_index, &part_offset);
			for (long vertex = 0; vertex < k_triangle_vertex_count; vertex++)
			{
				can_test_triangle = can_test_triangle &&
					structure_section_get_vertex(section, indices[vertex], &vertices[vertex] PORT_ALSO(&any_vertex));
			}
			if (can_test_triangle &&
				point_is_on_triangle(&point, &vertices[0], &vertices[1], &vertices[2], &triangle->u, &triangle->v))
			{
				// A failed part lookup leaves part_offset unset even on a triangle hit, as in the original.
				triangle->first_index = part_offset;
				triangle->triangle_index = reference->triangle_index;
				triangle->part_lookup_zero = zero_out;
				triangle->part_index = part_index;
				triangle->cluster_index = leaf->cluster_index;
				triangle->instance_index = collision->geometry_instance_index;
				result = true;
				break;
			}
		}
	}
	return result;
}

#include "collision_model_lookup.h"

struct s_vertex_position_bounds;

// Returns true if it finds a triangle on the object's render model that contains the hit point.
// The permutation is the version of the hit region that the object currently shows.
// Search its section at the lightmap detail level. The model node that moves with the hit part
// of the object selects a list of triangles. Each triangle's BSP node supplies a plane to compare
// with the hit plane. When node transforms are available, move the hit point into model space
// to test the vertices.
// @retail 0x14a8e0
bool __stdcall render_model_get_lightmap_triangle(s_collision_test_result const *collision,
	long model_index, s_structure_lightmap_triangle *triangle)
{
	bool result = false;
	{
		triangle->part_lookup_zero = NONE;
		triangle->object_index = NONE;
		triangle->section_index = NONE;
		triangle->part_index = NONE;
		triangle->first_index = NONE;
		triangle->triangle_index = NONE;
		triangle->render_model_index = NONE;
		triangle->collision_model_index = NONE;
		s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
		// The section: that of the permutation that the region shows, at the detail level for the light
		byte *region_permutation_indices;
		long region_count;
		object_get_region_arrays(collision->struck_object_index, &region_count, &region_permutation_indices, NULL, NULL);
		s_render_model_region_sections *region_data = &model->regions[collision->region_index];
		if (region_permutation_indices[collision->region_index] != k_no_render_model_section)
		{
			triangle->section_index =
				region_data->permutations[(char)region_permutation_indices[collision->region_index]]
					.section_indices[k_lightmap_detail_level];
		}
		else
			triangle->section_index = k_no_render_model_section;
		long section_index = triangle->section_index;
		if (section_index == k_no_render_model_section)
			goto done;
		// TABLE_ENTRY steps to model->sections[section_index] in bytes to match the original code.
		s_model_section_record *section = TABLE_ENTRY(s_model_section_record, model->sections, section_index);
		// Reading the bounds early and using a pointer to lookup match the original's code.
		s_vertex_position_bounds const *bounds = (s_vertex_position_bounds const *)model->vertex_bounds;
		if (!geometry_cache_block_acquire(&section->block, k_geometry_block_read_and_wait))
			goto done;
		// The point of the hit in the space of the model's default pose
		s_object_common_datum *object = OBJECT_DATUM_AT(collision->struck_object_index);
		point3f point = collision->point;
		long transform_count = object->node_matrices_size / sizeof(transform4x3f);
		if (transform_count > 0)
		{
			// This is object_node_transform using the object already in hand, without another pool lookup.
			transform4x3f *matrix = (transform4x3f *)((byte *)object + object->node_matrices_offset) + collision->node_index;
			matrix4x3_unapply_point(matrix, &collision->point, &point);
			matrix = &model->nodes[collision->node_index].inverse;
			matrix4x3_unapply_point(matrix, &point, &point);
		}
		// The collision bsp that was hit, and the triangles of the section that belong to its node
		s_collision_model_lookup lookup;
		s_collision_model_lookup *lookup_pointer = &lookup;
		if (!lookup_pointer->initialize(collision->struck_object_index))
			goto done;
		s_bsp3d *bsp = (s_bsp3d *)collision_model_object_resolve_bsp_key(lookup_pointer,
			collision->bsp_key);
		s_render_model_section_triangles *section_triangles = &model->section_triangles[triangle->section_index];
		// The node list follows the draw geometry at the start of the cached section.
		s_render_model_section_geometry *section_mesh = (s_render_model_section_geometry *)section->geometry;
		long node_count = section_mesh->node_count;
		if (node_count <= 0)
			goto done;
		byte *nodes = section_mesh->nodes;
		long section_node_index = NONE;
		for (long node = 0; node < node_count; ++node)
		{
			if (nodes[node] == collision->node_index)
			{
				section_node_index = node;
				break;
			}
		}
		if (section_node_index == NONE)
			goto done;
		s_render_model_node_triangles *node_triangles = &section_triangles->nodes[section_node_index];
		if (node_triangles->leaf_count != bsp->leaf_count)
			goto done;
		// Each triangle at the leaf that was hit, if it lies in the plane of the hit
		s_structure_leaf *leaf = &node_triangles->leaves[collision->bsp_surface_reference[_bsp_link_to_leaf]];
		for (long reference_index = leaf->first_triangle;
			reference_index < leaf->first_triangle + leaf->triangle_count; ++reference_index)
		{
			if (reference_index < 0 || reference_index >= node_triangles->triangle_count)
				continue;
			s_structure_triangle_reference *reference = &node_triangles->triangle_references[reference_index];
			long bsp_node = reference->node_index;
			if (bsp_node == NONE)
				goto done;
			if (bsp_node >= bsp->node_count)
				continue;
			s_bsp3d_node *bsp_nodes = bsp->nodes;
			if ((word)bsp_nodes[bsp_node].plane != (collision->bsp_surface_reference[_bsp_link_to_plane] & k_bsp3d_plane_index_mask))
				continue;
			section_mesh = (s_render_model_section_geometry *)section->geometry;
			word *indices = section_mesh->geometry.indices + reference->first_index;
			point3f vertices[k_triangle_vertex_count];
			long vertex_node;
			long vertex = 0;
			do
			{
				render_model_read_vertex_position(&section_mesh->geometry, indices[vertex],
					bounds, &vertices[vertex], &vertex_node);
				++vertex;
			} while (vertex < k_triangle_vertex_count);
			if (point_is_on_triangle(&point, &vertices[0], &vertices[1], &vertices[2], &triangle->u, &triangle->v))
			{
				triangle->part_lookup_zero = NONE;
				triangle->object_index = collision->struck_object_index;
				// The original searches while first_index is still NONE, so no part matches and part_index stays 0.
				triangle->part_index = 0;
				result = true;
				s_draw_geometry const *mesh_geometry = &section_mesh->geometry;
				for (long part = 0; part < mesh_geometry->part_count; ++part)
				{
					s_geometry_part_range const *part_range = &mesh_geometry->parts[part];
					if (triangle->first_index >= part_range->first &&
						triangle->first_index < part_range->first + part_range->count)
					{
						triangle->part_index = part;
						break;
					}
				}
				triangle->first_index = reference->first_index;
				triangle->triangle_index = reference->triangle_index;
				triangle->render_model_index = model_index;
				triangle->region_index = collision->region_index;
				triangle->node_index = vertex_node;
				goto done;
			}
		}
	}
done:
	return result;
}

/* Returns true if it finds a lightmap triangle along the line. With include_objects, any object type
   with lightmap models can be hit. Otherwise only scenery and machines can be hit besides level geometry.
   A scenery hit can supply a triangle only with policy _scenery_lightmap_policy_without_entry.
   The probe receives the starting point of the last attempt. */
// @retail 0x14af40
bool lightmap_trace_triangle(bool include_objects, point3f const *point, vector3f const *displacement,
	long ignore_object_index, bool excluded_scenery_scratch, void *triangle_address, point3f *probe)
{
	s_structure_lightmap_triangle *triangle = (s_structure_lightmap_triangle *)triangle_address;
	long flags;
	long attempts;
	byte collision[sizeof(s_collision_test_result)];
	((s_collision_test_result *)collision)->material_type = NONE;
	bool result = false;
	*probe = *point;
	flags = include_objects ? k_collision_lightmap_objects_mask : k_collision_lightmap_scenery_machines_mask;
	if (!structure_lightmap_available())
		return false;
	triangle->cluster_index = NONE;
	triangle->instance_index = NONE;
	triangle->object_index = NONE;
	attempts = 0;
	bool retry;
	// Trace along the line and take the triangle of the level or of a render model at each hit.
	do
	{
		retry = false;
		if (!collision_trace_line(flags, probe, displacement, ignore_object_index, NONE,
			(s_collision_test_result *)collision)) break;
		long object_index = ((s_collision_test_result *)collision)->struck_object_index;
		bool search_level_geometry = true;
		if (object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			// The incoming value is ignored. Excluded scenery also skips the level trace.
			excluded_scenery_scratch = object->object_type == _object_kind_scenery &&
				((s_scenery_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->lightmap_policy !=
					_scenery_lightmap_policy_without_entry;
			search_level_geometry = false;
			bool found = !excluded_scenery_scratch && object_get_lightmap_models(object_index, &triangle->render_model_index,
				&triangle->collision_model_index);
			if (!found)
			{
				if (!(excluded_scenery_scratch | found))
				{
					// Retry from the same start, ignoring objects for this and later attempts.
					flags = k_collision_level_geometry_skip_surface_bit_1_mask;
					search_level_geometry = collision_trace_line(flags, probe, displacement, NONE, NONE,
						(s_collision_test_result *)collision);
				}
			}
			else
				result = render_model_get_lightmap_triangle((s_collision_test_result *)collision,
					triangle->render_model_index, triangle);
		}
		if (search_level_geometry)
			result = structure_get_lightmap_triangle((s_collision_test_result *)collision, triangle);

		// Each advance needs a new two-sided hit without a triangle. The whole search allows two advances.
		if (!result && (((s_collision_test_result *)collision)->bsp_surface_flags[0] & k_surface_two_sided_flag) &&
			++attempts < k_lightmap_trace_limit)
		{
			probe->x += displacement->i * k_lightmap_trace_step;
			probe->y += displacement->j * k_lightmap_trace_step;
			probe->z += displacement->k * k_lightmap_trace_step;
			retry = true;
		}
	} while (retry);
	return result;
}
